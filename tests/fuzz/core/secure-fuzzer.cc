/*
 * SPDX-FileCopyrightText: 2025-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Fuzz testing on WeeChat core secured data functions */

extern "C"
{
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>

#include <gcrypt.h>

#include "src/core/core-config.h"
#include "src/core/core-network.h"
#include "src/core/core-secure.h"
#include "src/core/core-secure-config.h"
#include "src/core/core-string.h"

extern int secure_kdf_time_cost;
extern int secure_kdf_memory_cost;
extern int secure_derive_key (const char *salt, const char *passphrase,
                              unsigned char *key, int length_key);
}

extern "C" int
LLVMFuzzerInitialize (int *argc, char ***argv)
{
    /* Make C++ compiler happy. */
    (void) argc;
    (void) argv;

    network_init_gcrypt ();
    string_init ();
    secure_init ();
    secure_config_init ();
    config_weechat_init ();

    /* Derive keys of secured data faster. */
    secure_kdf_time_cost = 1;
    secure_kdf_memory_cost = 8;

    return 0;
}

extern "C" int
LLVMFuzzerTestOneInput (const uint8_t *data, size_t size)
{
    char *str, hash[1024], *encrypted, *decrypted;
    int length_encrypted, length_decrypted;

    /* Ignore empty or huge data. */
    if ((size == 0) || (size > 65536))
        return 0;

    str = (char *)malloc (size + 1);
    memcpy (str, data, size);
    str[size] = '\0';

    if (size >= 8)
        secure_derive_key (str, str, (unsigned char *)hash, sizeof (hash));

    /* Encrypt and decrypt the string, including the final '\0'. */
    encrypted = NULL;
    decrypted = NULL;
    length_encrypted = 0;
    length_decrypted = 0;
    config_file_option_set (secure_config_crypt_salt, "on", 1);
    secure_encrypt_data (str, size + 1, GCRY_MD_SHA512, GCRY_CIPHER_AES256, "test", &encrypted, &length_encrypted);
    secure_decrypt_data (encrypted, length_encrypted, GCRY_MD_SHA512, GCRY_CIPHER_AES256, "test", &decrypted, &length_decrypted);
    assert ((size_t)length_decrypted == size + 1);
    assert (memcmp (decrypted, str, length_decrypted) == 0);
    free (encrypted);
    free (decrypted);
    config_file_option_set (secure_config_crypt_salt, "off", 1);
    encrypted = NULL;
    secure_encrypt_data (str, size + 1, GCRY_MD_SHA512, GCRY_CIPHER_AES256, "test", &encrypted, &length_encrypted);
    free (encrypted);
    config_file_option_reset (secure_config_crypt_salt, 1);

    /*
     * Decrypt the input; if it has parameters of Argon2id, limit them so
     * that the key is derived quickly: time cost and parallelism from 0 to 3
     * (high bit kept to test invalid values), memory cost from 0 to 63 KiB.
     */
    if ((size >= SECURE_DATA_MAGIC_SIZE + SECURE_DATA_KDF_PARAMS_SIZE)
        && (memcmp (str, SECURE_DATA_MAGIC, SECURE_DATA_MAGIC_SIZE) == 0))
    {
        str[SECURE_DATA_MAGIC_SIZE] &= 0x80;
        str[SECURE_DATA_MAGIC_SIZE + 1] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 2] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 3] &= 0x03;
        str[SECURE_DATA_MAGIC_SIZE + 4] &= 0x80;
        str[SECURE_DATA_MAGIC_SIZE + 5] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 6] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 7] &= 0x3F;
        str[SECURE_DATA_MAGIC_SIZE + 8] &= 0x80;
        str[SECURE_DATA_MAGIC_SIZE + 9] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 10] = 0;
        str[SECURE_DATA_MAGIC_SIZE + 11] &= 0x03;
    }
    decrypted = NULL;
    secure_decrypt_data (str, size, GCRY_MD_SHA512, GCRY_CIPHER_AES256, "test", &decrypted, &length_decrypted);
    free (decrypted);

    free (str);

    return 0;
}
