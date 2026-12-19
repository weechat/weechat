/*
 * SPDX-FileCopyrightText: 2013-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Secured data configuration options (file sec.conf) */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <gcrypt.h>

#include "weechat.h"
#include "core-config-file.h"
#include "core-crypto.h"
#include "core-hashtable.h"
#include "core-secure.h"
#include "core-secure-config.h"
#include "core-string.h"
#include "../gui/gui-chat.h"
#include "../gui/gui-main.h"
#include "../gui/gui-window.h"
#include "../plugins/plugin.h"

struct t_config_file *secure_config_file = NULL;

struct t_config_section *secure_config_section_crypt = NULL;
struct t_config_section *secure_config_section_data = NULL;

struct t_config_option *secure_config_crypt_cipher = NULL;
struct t_config_option *secure_config_crypt_hash_algo = NULL;
struct t_config_option *secure_config_crypt_passphrase_command = NULL;
struct t_config_option *secure_config_crypt_salt = NULL;

int secure_config_loading = 0;


/*
 * Get passphrase from user and put it in variable "secure_passphrase".
 */

void
secure_config_get_passphrase_from_user (const char *error)
{
    const char *prompt[5];
    char passphrase[SECURE_PASSPHRASE_MAX_LENGTH + 1];

    prompt[0] = _("Please enter your passphrase to decrypt the data secured "
                  "by WeeChat:");
    prompt[1] = _("(enter just one space to skip the passphrase, but this "
                  "will DISABLE all secured data!)");
    prompt[2] = _("(press ctrl-c to exit WeeChat now)");
    prompt[3] = error;
    prompt[4] = NULL;

    while (1)
    {
        gui_main_get_password (prompt, passphrase, sizeof (passphrase));
        if (secure_passphrase)
        {
            free (secure_passphrase);
            secure_passphrase = NULL;
        }
        if (passphrase[0])
        {
            /* The special value " " (one space) disables passphrase. */
            if (strcmp (passphrase, " ") == 0)
            {
                gui_chat_printf (NULL,
                                 _("To recover your secured data, you can "
                                   "use /secure decrypt (see /help secure)"));
            }
            else if (strcmp (passphrase, "\x03") == 0)
            {
                /* Ctrl-c pressed, just exit now. */
                exit (1);
            }
            else
                secure_passphrase = strdup (passphrase);
            return;
        }
    }
}

/*
 * Get passphrase from a command.
 *
 * Return passphrase from command output (only the first line with max length
 * of SECURE_PASSPHRASE_MAX_LENGTH chars), or NULL if error.
 *
 * Note: result must be freed after use.
 */

char *
secure_config_get_passphrase_from_command (const char *command)
{
    FILE *file;
    char *passphrase, *pos, buffer[SECURE_PASSPHRASE_MAX_LENGTH + 1];
    size_t num_read, count;

    passphrase = NULL;

    file = popen (command, "r");
    if (!file)
        return NULL;

    /*
     * Read the output until end of file or until the max length is reached;
     * a read interrupted by a signal is retried.
     */
    num_read = 0;
    while (num_read < sizeof (buffer) - 1)
    {
        count = fread (buffer + num_read, 1,
                       sizeof (buffer) - 1 - num_read, file);
        num_read += count;
        if (feof (file))
            break;
        if (ferror (file))
        {
            /* Read interrupted by a signal: clear error and read again. */
            if (errno == EINTR)
            {
                clearerr (file);
                continue;
            }
            break;
        }
    }

    if (num_read > 0)
    {
        buffer[num_read] = '\0';
        pos = strchr (buffer, '\r');
        if (pos)
            pos[0] = '\0';
        pos = strchr (buffer, '\n');
        if (pos)
            pos[0] = '\0';
        if (buffer[0])
            passphrase = strdup (buffer);
    }

    pclose (file);

    return passphrase;
}

/*
 * Reload secured data configuration file.
 *
 * Return:
 *   WEECHAT_CONFIG_READ_OK: OK
 *   WEECHAT_CONFIG_READ_MEMORY_ERROR: not enough memory
 *   WEECHAT_CONFIG_READ_FILE_NOT_FOUND: file not found or read error
 */

int
secure_config_reload_cb (const void *pointer, void *data,
                         struct t_config_file *config_file)
{
    int rc;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    if (secure_hashtable_data_encrypted->items_count > 0)
    {
        gui_chat_printf (NULL,
                         _("%sUnable to reload file sec.conf because there is "
                           "still encrypted data (use /secure decrypt, see "
                           "/help secure)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR]);
        return WEECHAT_CONFIG_READ_FILE_NOT_FOUND;
    }

    secure_data_encrypted = 0;

    /* Remove all secured data. */
    hashtable_remove_all (secure_hashtable_data);

    rc = config_file_reload (config_file);

    secure_derive_key_free_last ();

    return rc;
}

/*
 * Callback for changes on some options "weechat.crypt.*" (that cannot be
 * changed if there are encrypted data.
 */

int
secure_config_check_crypt_option_cb (const void *pointer, void *data,
                                     struct t_config_option *option,
                                     const char *value)
{
    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) value;

    /* Any value allowed while reading config. */
    if (secure_config_loading)
        return 1;

    /* No encrypted data => changes allowed. */
    if (secure_hashtable_data_encrypted->items_count == 0)
        return 1;

    gui_chat_printf (NULL,
                     _("%sOption %s.%s.%s cannot be changed because there "
                       "are still encrypted data"),
                     gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                     option->config_file->name,
                     option->section->name,
                     option->name);
    return 0;
}

/*
 * Read a data option in secured data configuration file.
 *
 * On startup, the passphrase is asked again if the first data cannot be
 * decrypted because of a wrong passphrase (other errors are displayed); data
 * that cannot be decrypted is kept encrypted in hashtable
 * secure_hashtable_data_encrypted, so that it is not lost.
 */

int
secure_config_data_read_cb (const void *pointer, void *data,
                            struct t_config_file *config_file,
                            struct t_config_section *section,
                            const char *option_name, const char *value)
{
    char *buffer, *decrypted, str_error[1024];
    int length_buffer, length_decrypted, rc, hash_algo, cipher;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;
    (void) config_file;
    (void) section;

    if (!option_name || !value || !value[0])
    {
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    /* Special line indicating if a passphrase must be used to decrypt data. */
    if (strcmp (option_name, SECURE_DATA_PASSPHRASE_FLAG) == 0)
    {
        secure_data_encrypted = config_file_string_to_boolean (value);
        if (secure_data_encrypted && !secure_passphrase && !gui_init_ok)
        {
            /*
             * If a passphrase command is set, read passphrase from the output
             * of the command.
             */
            if (CONFIG_STRING(secure_config_crypt_passphrase_command)[0])
            {
                secure_passphrase = secure_config_get_passphrase_from_command (
                    CONFIG_STRING(secure_config_crypt_passphrase_command));
            }

            /* Ask passphrase to the user (if no file, or file not found). */
            if (!secure_passphrase)
                secure_config_get_passphrase_from_user ("");
        }
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    if (!secure_data_encrypted)
    {
        /* Clear data: just store value in hashtable. */
        hashtable_set (secure_hashtable_data, option_name, value);
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    /* Check that passphrase is set. */
    if (!secure_passphrase)
    {
        gui_chat_printf (NULL,
                         _("%sPassphrase is not set, unable to decrypt data \"%s\""),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         option_name);
        hashtable_set (secure_hashtable_data_encrypted, option_name, value);
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    /* Get hash algorithm. */
    hash_algo = weecrypto_get_hash_algo (
        config_file_option_string (secure_config_crypt_hash_algo));
    if (hash_algo == GCRY_MD_NONE)
    {
        gui_chat_printf (
            NULL,
            _("%sFailed to decrypt data \"%s\": hash algorithm \"%s\" is not "
              "available (libgcrypt version is too old?)"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            option_name,
            config_file_option_string (secure_config_crypt_hash_algo));
        hashtable_set (secure_hashtable_data_encrypted, option_name, value);
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    /* Get cipher. */
    cipher = weecrypto_get_cipher (
        config_file_option_string (secure_config_crypt_cipher));
    if (cipher == GCRY_CIPHER_NONE)
    {
        gui_chat_printf (
            NULL,
            _("%sFailed to decrypt data \"%s\": cipher \"%s\" is not "
              "available (libgcrypt version is too old?)"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            option_name,
            config_file_option_string (secure_config_crypt_cipher));
        hashtable_set (secure_hashtable_data_encrypted, option_name, value);
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
    }

    /* Decrypt data. */
    buffer = malloc (strlen (value) + 1);
    if (!buffer)
        return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;

    length_buffer = string_base16_decode (value, buffer);
    while (1)
    {
        decrypted = NULL;
        length_decrypted = 0;
        rc = secure_decrypt_data (
            buffer,
            length_buffer,
            hash_algo,
            cipher,
            secure_passphrase,
            &decrypted,
            &length_decrypted);
        if (rc == 0)
        {
            if (decrypted)
            {
                hashtable_set (secure_hashtable_data, option_name,
                               decrypted);
                free (decrypted);
                break;
            }
        }
        else
        {
            free (decrypted);
            /*
             * If the error is not caused by a wrong passphrase (for example
             * invalid parameters of Argon2id or not enough memory), the
             * passphrase is not asked again: the data could never be
             * decrypted; this data is kept encrypted.
             */
            if (rc != -8)
            {
                gui_chat_printf (NULL,
                                 _("%sFailed to decrypt data \"%s\" "
                                   "(decrypt error: %s)"),
                                 gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                                 option_name,
                                 secure_decrypt_error[(rc * -1) - 1]);
                hashtable_set (secure_hashtable_data_encrypted, option_name,
                               value);
                break;
            }
            /*
             * Ask the passphrase again only on startup and if no data has
             * been read yet: otherwise the passphrase could be removed (in
             * headless mode or if the user skips it), then the data already
             * read would be written as plain text and this data would be
             * lost; this data is kept encrypted instead.
             */
            if (gui_init_ok || (secure_hashtable_data->items_count > 0))
            {
                gui_chat_printf (NULL,
                                 _("%sWrong passphrase, unable to decrypt data "
                                   "\"%s\""),
                                 gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                                 option_name);
                /* Keep data encrypted, so that it is not lost. */
                hashtable_set (secure_hashtable_data_encrypted, option_name,
                               value);
                break;
            }
            snprintf (str_error, sizeof (str_error),
                      _("*** Wrong passphrase (decrypt error: %s) ***"),
                      secure_decrypt_error[(rc * -1) - 1]);
            secure_config_get_passphrase_from_user (str_error);
            if (!secure_passphrase)
            {
                gui_chat_printf (NULL,
                                 _("%sPassphrase is not set, unable to decrypt "
                                   "data \"%s\""),
                                 gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                                 option_name);
                hashtable_set (secure_hashtable_data_encrypted, option_name,
                               value);
                break;
            }
        }
    }
    free (buffer);

    return WEECHAT_CONFIG_OPTION_SET_OK_SAME_VALUE;
}

/*
 * Encrypt data and write it in secured data configuration file.
 *
 * If the data is written, the counter of data written is incremented in the
 * context; in case of error (data not encrypted or not written), the flag
 * "error" is set in the context and the next data is not written.
 */

void
secure_config_data_write_map_cb (void *data,
                                 struct t_hashtable *hashtable,
                                 const void *key, const void *value)
{
    struct t_secure_config_data_write *ctx;
    char *buffer, *buffer_base16;
    int length_buffer, rc, hash_algo, cipher;

    /* Make C compiler happy. */
    (void) hashtable;

    ctx = (struct t_secure_config_data_write *)data;

    if (ctx->error)
        return;

    if (!secure_passphrase)
    {
        /* Store password as plain text. */
        if (config_file_write_line (ctx->config_file, key,
                                    "\"%s\"", (const char *)value))
        {
            ctx->count++;
        }
        else
        {
            ctx->error = 1;
        }
        return;
    }

    hash_algo = weecrypto_get_hash_algo (
        config_file_option_string (secure_config_crypt_hash_algo));
    if (hash_algo == GCRY_MD_NONE)
    {
        gui_chat_printf (
            NULL,
            _("%sFailed to encrypt data \"%s\": hash algorithm \"%s\" is not "
              "available (libgcrypt version is too old?)"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            key,
            config_file_option_string (secure_config_crypt_hash_algo));
        ctx->error = 1;
        return;
    }

    cipher = weecrypto_get_cipher (
        config_file_option_string (secure_config_crypt_cipher));
    if (cipher == GCRY_CIPHER_NONE)
    {
        gui_chat_printf (
            NULL,
            _("%sFailed to encrypt data \"%s\": cipher \"%s\" is not "
              "available (libgcrypt version is too old?)"),
            gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
            key,
            config_file_option_string (secure_config_crypt_cipher));
        ctx->error = 1;
        return;
    }

    /* Encrypt password using passphrase. */
    buffer = NULL;
    length_buffer = 0;
    rc = secure_encrypt_data (
        (const char *)value, strlen ((const char *)value) + 1,
        hash_algo,
        cipher,
        secure_passphrase,
        &buffer,
        &length_buffer);
    if ((rc != 0) || !buffer)
    {
        gui_chat_printf (NULL,
                         _("%sFailed to encrypt data \"%s\" (%d)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         key, rc);
        free (buffer);
        ctx->error = 1;
        return;
    }

    buffer_base16 = malloc ((length_buffer * 2) + 1);
    if (buffer_base16
        && (string_base16_encode (buffer, length_buffer, buffer_base16) >= 0)
        && config_file_write_line (ctx->config_file, key,
                                   "\"%s\"", buffer_base16))
    {
        ctx->count++;
    }
    else
    {
        ctx->error = 1;
    }
    free (buffer_base16);
    free (buffer);
}

/*
 * Write already encrypted data in secured data configuration file.
 *
 * If the data is written, the counter of data written is incremented in the
 * context; in case of error, the flag "error" is set in the context and the
 * next data is not written.
 */

void
secure_config_data_write_map_encrypted_cb (void *data,
                                           struct t_hashtable *hashtable,
                                           const void *key, const void *value)
{
    struct t_secure_config_data_write *ctx;

    /* Make C compiler happy. */
    (void) hashtable;

    ctx = (struct t_secure_config_data_write *)data;

    if (ctx->error)
        return;

    /* Store data as-is (it is already encrypted). */
    if (config_file_write_line (ctx->config_file, key,
                                "\"%s\"", (const char *)value))
    {
        ctx->count++;
    }
    else
    {
        ctx->error = 1;
    }
}

/*
 * Write section "data" in secured data configuration file.
 *
 * If a data cannot be encrypted or written (or if not all data is written),
 * an error is returned, so that the file is not written and the data is not
 * lost.
 */

int
secure_config_data_write_cb (const void *pointer, void *data,
                             struct t_config_file *config_file,
                             const char *section_name)
{
    struct t_secure_config_data_write ctx;
    int count_expected;

    /* Make C compiler happy. */
    (void) pointer;
    (void) data;

    ctx.config_file = config_file;
    ctx.error = 0;
    ctx.count = 0;
    count_expected = secure_hashtable_data->items_count
        + secure_hashtable_data_encrypted->items_count;

    /* Write name of section. */
    if (!config_file_write_line (config_file, section_name, NULL))
        return WEECHAT_CONFIG_WRITE_ERROR;

    if (secure_hashtable_data->items_count > 0)
    {
        /*
         * Write a special line indicating if a passphrase must be used to
         * decrypt data (if not, then data is stored as plain text).
         */
        if (!config_file_write_line (config_file,
                                     SECURE_DATA_PASSPHRASE_FLAG,
                                     (secure_passphrase) ? "on" : "off"))
        {
            return WEECHAT_CONFIG_WRITE_ERROR;
        }
        /* Encrypt and write secured data. */
        hashtable_map_sorted (secure_hashtable_data,
                              &secure_config_data_write_map_cb, &ctx);
        /*
         * Write as-is the data that could not be decrypted with the
         * passphrase (if any), so that it is not lost.
         */
        if (secure_passphrase
            && (secure_hashtable_data_encrypted->items_count > 0))
        {
            hashtable_map_sorted (secure_hashtable_data_encrypted,
                                  &secure_config_data_write_map_encrypted_cb,
                                  &ctx);
        }
    }
    else if (secure_hashtable_data_encrypted->items_count > 0)
    {
        /*
         * If there is encrypted data, that means passphrase was not set and
         * we were unable to decrypt => just save the encrypted content
         * as-is (so that content of sec.conf is not lost).
         */
        if (!config_file_write_line (config_file,
                                     SECURE_DATA_PASSPHRASE_FLAG, "on"))
        {
            return WEECHAT_CONFIG_WRITE_ERROR;
        }
        hashtable_map_sorted (secure_hashtable_data_encrypted,
                              &secure_config_data_write_map_encrypted_cb,
                              &ctx);
    }

    /*
     * Data not written: the hashtable could not be sorted (not enough
     * memory), or data still encrypted cannot be written with data stored
     * as plain text (no passphrase).
     */
    if (ctx.count != count_expected)
        ctx.error = 1;

    return (ctx.error) ? WEECHAT_CONFIG_WRITE_ERROR : WEECHAT_CONFIG_WRITE_OK;
}

/*
 * Create options in secured data configuration.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
secure_config_init_options (void)
{
    secure_config_file = config_file_new (NULL, SECURE_CONFIG_PRIO_NAME,
                                          &secure_config_reload_cb, NULL, NULL);
    if (!secure_config_file)
        return 0;

    if (!config_file_set_version (secure_config_file, SECURE_CONFIG_VERSION,
                                  NULL, NULL, NULL))
    {
        config_file_free (secure_config_file);
        secure_config_file = NULL;
        return 0;
    }

    /* Crypt */
    secure_config_section_crypt = config_file_new_section (
        secure_config_file, "crypt",
        0, 0,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);
    if (secure_config_section_crypt)
    {
        secure_config_crypt_cipher = config_file_new_option (
            secure_config_file, secure_config_section_crypt,
            "cipher", "enum",
            N_("cipher used to crypt data (the number after algorithm is the "
               "size of the key in bits)"),
            "aes128|aes192|aes256", 0, 0, "aes256", NULL, 0,
            &secure_config_check_crypt_option_cb, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        secure_config_crypt_hash_algo = config_file_new_option (
            secure_config_file, secure_config_section_crypt,
            "hash_algo", "enum",
            N_("hash algorithm used to check the decrypted data; "
               "some of them require a specific libgcrypt version: "
               "sha3-*: libgcrypt >= 1.7.0, "
               "blake2*: libgcrypt >= 1.8.0, "
               "sha512-*: libgcrypt >= 1.9.4"),
            "sha224|sha256|sha384|sha512"
            "|sha512-224|sha512-256"
            "|sha3-224|sha3-256|sha3-384|sha3-512"
            "|blake2b-160|blake2b-256|blake2b-384|blake2b-512"
            "|blake2s-128|blake2s-160|blake2s-224|blake2s-256",
            0, 0, "sha256", NULL, 0,
            &secure_config_check_crypt_option_cb, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        secure_config_crypt_passphrase_command = config_file_new_option (
            secure_config_file, secure_config_section_crypt,
            "passphrase_command", "string",
            N_("read the passphrase from the output of this system command "
               "(only the first line is used and it must not contain any extra "
               "character); this option is used only when reading file "
               "sec.conf and if the environment variable \"WEECHAT_PASSPHRASE\" "
               "is not set (the environment variable has higher priority); "
               "example with password-store: "
               "\"/usr/bin/pass show weechat/passphrase\""),
            NULL, 0, 0, "", NULL, 0,
            NULL, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
        secure_config_crypt_salt = config_file_new_option (
            secure_config_file, secure_config_section_crypt,
            "salt", "boolean",
            N_("use a random salt and initialization vector to encrypt data "
               "(recommended for maximum security); when enabled, the content "
               "of encrypted data in file sec.conf is different on each write "
               "of the file; when disabled, the content is always the same "
               "(useful if you put the file sec.conf in a version control "
               "system), but identical data have the same encrypted value, so "
               "it is possible to see which data are identical in the file"),
            NULL, 0, 0, "on", NULL, 0,
            &secure_config_check_crypt_option_cb, NULL, NULL,
            NULL, NULL, NULL,
            NULL, NULL, NULL);
    }

    /* Data */
    secure_config_section_data = config_file_new_section (
        secure_config_file, "data",
        0, 0,
        &secure_config_data_read_cb, NULL, NULL,
        &secure_config_data_write_cb, NULL, NULL,
        &secure_config_data_write_cb, NULL, NULL,
        NULL, NULL, NULL,
        NULL, NULL, NULL);

    return 1;
}

/*
 * Read secured data configuration file.
 *
 * Return:
 *   WEECHAT_CONFIG_READ_OK: OK
 *   WEECHAT_CONFIG_READ_MEMORY_ERROR: not enough memory
 *   WEECHAT_CONFIG_READ_FILE_NOT_FOUND: file not found or read error
 */

int
secure_config_read (void)
{
    int rc;

    secure_data_encrypted = 0;

    secure_config_loading = 1;
    rc = config_file_read (secure_config_file);
    secure_config_loading = 0;

    secure_derive_key_free_last ();

    return rc;
}

/*
 * Write secured data configuration file.
 *
 * Return:
 *   WEECHAT_CONFIG_WRITE_OK: OK
 *   WEECHAT_CONFIG_WRITE_ERROR: error
 *   WEECHAT_CONFIG_WRITE_MEMORY_ERROR: not enough memory
 */

int
secure_config_write (void)
{
    return config_file_write (secure_config_file);
}

/*
 * Initialize secured data configuration.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
secure_config_init (void)
{
    int rc;

    rc = secure_config_init_options ();

    if (!rc)
    {
        gui_chat_printf (NULL,
                         _("FATAL: error initializing configuration options"));
    }

    return rc;
}

/*
 * Free secured data file and variables.
 */

void
secure_config_free (void)
{
    config_file_free (secure_config_file);
    secure_config_file = NULL;
}
