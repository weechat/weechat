/*
 * SPDX-FileCopyrightText: 2018-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test secured data functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <string.h>
#include <gcrypt.h>
#include "src/core/core-config-file.h"
#include "src/core/core-crypto.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-secure.h"
#include "src/core/core-secure-config.h"
#include "src/core/core-string.h"

#define SECURE_PASSPHRASE "this_is_a_secret_passphrase"
#define SECURE_PASSWORD "this_is_a_secret_password"

extern int secure_kdf_time_cost;
extern int secure_kdf_memory_cost;
extern int secure_kdf_parallelism;
extern struct t_secure_kdf_key secure_kdf_key_saved;
extern struct t_secure_kdf_key secure_kdf_key_last;
extern void secure_wipe (void *pointer, size_t size);
extern void secure_write_int (unsigned char *buffer, int value);
extern int secure_read_int (const unsigned char *buffer);
extern int secure_derive_key (const char *salt, const char *passphrase,
                              unsigned char *key, int length_key);
extern int secure_derive_key_argon2 (const char *salt, const char *passphrase,
                                     int time_cost, int memory_cost,
                                     int parallelism, unsigned char *key);
extern void secure_derive_key_save (const char *salt, const char *passphrase,
                                    int time_cost, int memory_cost,
                                    int parallelism, const unsigned char *key);
}

/*
 * Encrypt data with a passphrase and return it encoded in base16, as stored
 * in file sec.conf.
 *
 * Note: result must be freed after use.
 */

char *
test_secure_encrypt_base16 (const char *passphrase, const char *data)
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

TEST_GROUP(CoreSecure)
{
};

/*
 * Test functions:
 *   secure_derive_key
 */

TEST(CoreSecure, DeriveKey)
{
    char salt[SECURE_SALT_SIZE], zeroes[32];
    unsigned char *key;
    const char *passphrase = "this is the passphrase";
    const char *sha512 = "a81161a80731aa439adff8dfde94540a258b5d912f3579ec7b4"
        "709968ed0f466e9c63f29d86196aee2c2725f046ef1c074ee790dbabb2ddb09ce85d"
        "4a12bba0e";
    unsigned char sha512_bin[64 + 1];

    memset (salt, 'A', SECURE_SALT_SIZE);
    memset (zeroes, 0, 32);
    key = (unsigned char *)malloc (64);  /* SHA512 */
    string_base16_decode (sha512, (char *)sha512_bin);

    LONGS_EQUAL(0, secure_derive_key (NULL, NULL, NULL, 0));
    LONGS_EQUAL(0, secure_derive_key (salt, NULL, NULL, 0));
    LONGS_EQUAL(0, secure_derive_key (salt, passphrase, NULL, 0));
    LONGS_EQUAL(0, secure_derive_key (salt, passphrase, key, 0));

    /* Test with key size == 64 (SHA512) */
    memset (key, 0, 64);
    LONGS_EQUAL(1, secure_derive_key (salt, passphrase, key, 64));
    MEMCMP_EQUAL(sha512_bin, key, 64);

    /* Test with key size == 32 (too small for SHA512) */
    memset (key, 0, 64);
    LONGS_EQUAL(1, secure_derive_key (salt, passphrase, key, 32));
    MEMCMP_EQUAL(sha512_bin, key, 32);
    MEMCMP_EQUAL(zeroes, key + 32, 32);

    free (key);
}

/*
 * Test functions:
 *   secure_wipe
 */

TEST(CoreSecure, Wipe)
{
    char buffer[8], zeroes[8];

    memset (zeroes, 0, sizeof (zeroes));

    secure_wipe (NULL, 0);
    secure_wipe (NULL, 8);

    memcpy (buffer, "abcdefgh", 8);
    secure_wipe (buffer, 0);
    MEMCMP_EQUAL("abcdefgh", buffer, 8);

    secure_wipe (buffer, 4);
    MEMCMP_EQUAL(zeroes, buffer, 4);
    MEMCMP_EQUAL("efgh", buffer + 4, 4);

    secure_wipe (buffer, sizeof (buffer));
    MEMCMP_EQUAL(zeroes, buffer, 8);
}

/*
 * Test functions:
 *   secure_write_int
 *   secure_read_int
 */

TEST(CoreSecure, WriteReadInt)
{
    unsigned char buffer[4];

    secure_write_int (buffer, 0);
    MEMCMP_EQUAL("\x00\x00\x00\x00", buffer, 4);
    LONGS_EQUAL(0, secure_read_int (buffer));

    secure_write_int (buffer, 19456);
    MEMCMP_EQUAL("\x00\x00\x4C\x00", buffer, 4);
    LONGS_EQUAL(19456, secure_read_int (buffer));

    secure_write_int (buffer, 0x7FFFFFFF);
    MEMCMP_EQUAL("\x7F\xFF\xFF\xFF", buffer, 4);
    LONGS_EQUAL(0x7FFFFFFF, secure_read_int (buffer));

    memcpy (buffer, "\x80\x00\x00\x00", 4);
    LONGS_EQUAL(-1, secure_read_int (buffer));
    memcpy (buffer, "\xFF\xFF\xFF\xFF", 4);
    LONGS_EQUAL(-1, secure_read_int (buffer));
}

/*
 * Test functions:
 *   secure_kdf_key_free
 *   secure_kdf_key_set
 *   secure_kdf_key_get
 *   secure_derive_key_argon2
 *   secure_derive_key_save
 *   secure_derive_key_free_last
 *   secure_derive_key_free
 */

TEST(CoreSecure, DeriveKeyArgon2)
{
    char salt[SECURE_KDF_SALT_SIZE];
    unsigned char key[SECURE_KDF_KEY_SIZE];
    const char *passphrase = "this is the passphrase";
    const char *argon2 = "b7517b5eeb1528b891d1ea931021a79ff26419639b526c554e7"
        "0398e09f714deda3531ea47a0cea3dad48a0f24669a35a784c556ee269470a400759"
        "19a977496";
    unsigned char argon2_bin[SECURE_KDF_KEY_SIZE + 1];
    unsigned char key_saved[SECURE_KDF_KEY_SIZE];

    memset (salt, 'A', SECURE_KDF_SALT_SIZE);
    memset (key_saved, 'K', sizeof (key_saved));
    string_base16_decode (argon2, (char *)argon2_bin);

    /* Free the key derived by other tests. */
    secure_derive_key_free ();

    LONGS_EQUAL(0, secure_derive_key_argon2 (NULL, NULL, 0, 0, 0, NULL));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, NULL, 2, 64, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, "", 2, 64, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1,
                                             NULL));

    /* Invalid parameters. */
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 0, 64, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase,
                                             SECURE_KDF_MAX_TIME_COST + 1,
                                             64, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 0, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2,
                                             SECURE_KDF_MAX_MEMORY_COST + 1,
                                             1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 64, 0, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 64,
                                             SECURE_KDF_MAX_PARALLELISM + 1,
                                             key));
    /* Memory cost too low for Argon2 (at least 8 KiB per lane). */
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 7, 1, key));
    LONGS_EQUAL(0, secure_derive_key_argon2 (salt, passphrase, 2, 8, 2, key));
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);

    /* Argon2id: time cost = 2, memory cost = 64 KiB, parallelism = 1. */
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1, key));
    MEMCMP_EQUAL(argon2_bin, key, SECURE_KDF_KEY_SIZE);

    /* The key is not saved by the derivation, it is the last key derived. */
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    STRCMP_EQUAL(passphrase, secure_kdf_key_last.passphrase);
    MEMCMP_EQUAL(argon2_bin, secure_kdf_key_last.key, SECURE_KDF_KEY_SIZE);

    /* The last key derived is returned without being derived again. */
    memset (secure_kdf_key_last.key, 'L', SECURE_KDF_KEY_SIZE);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1, key));
    MEMCMP_EQUAL(secure_kdf_key_last.key, key, SECURE_KDF_KEY_SIZE);

    /* Free the last key derived: the key is derived again. */
    secure_derive_key_free_last ();
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1, key));
    MEMCMP_EQUAL(argon2_bin, key, SECURE_KDF_KEY_SIZE);

    /* Save the key: it is returned without being derived again. */
    secure_derive_key_save (NULL, passphrase, 2, 64, 1, key_saved);
    secure_derive_key_save (salt, NULL, 2, 64, 1, key_saved);
    secure_derive_key_save (salt, passphrase, 2, 64, 1, NULL);
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    secure_derive_key_save (salt, passphrase, 2, 64, 1, key_saved);
    STRCMP_EQUAL(passphrase, secure_kdf_key_saved.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1, key));
    MEMCMP_EQUAL(key_saved, key, SECURE_KDF_KEY_SIZE);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, "other", 2, 64, 1, key));
    CHECK(memcmp (key_saved, key, SECURE_KDF_KEY_SIZE) != 0);
    secure_derive_key_save (salt, passphrase, 2, 64, 1, argon2_bin);

    /* Different key with other parameters. */
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 1, 64, 1, key));
    CHECK(memcmp (argon2_bin, key, SECURE_KDF_KEY_SIZE) != 0);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 72, 1, key));
    CHECK(memcmp (argon2_bin, key, SECURE_KDF_KEY_SIZE) != 0);
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 2, key));
    CHECK(memcmp (argon2_bin, key, SECURE_KDF_KEY_SIZE) != 0);

    /* Different key with another salt. */
    salt[SECURE_KDF_SALT_SIZE - 1] = 'B';
    memset (key, 0, sizeof (key));
    LONGS_EQUAL(1, secure_derive_key_argon2 (salt, passphrase, 2, 64, 1, key));
    CHECK(memcmp (argon2_bin, key, SECURE_KDF_KEY_SIZE) != 0);

    /* Free the saved key and the last key derived. */
    STRCMP_EQUAL(passphrase, secure_kdf_key_last.passphrase);
    secure_derive_key_free ();
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    memset (key, 0, sizeof (key));
    MEMCMP_EQUAL(key, secure_kdf_key_saved.key, SECURE_KDF_KEY_SIZE);
    MEMCMP_EQUAL(key, secure_kdf_key_last.key, SECURE_KDF_KEY_SIZE);
}

/*
 * Test functions:
 *   secure_encrypt_data
 *   secure_decrypt_data
 */

TEST(CoreSecure, EncryptDecryptData)
{
    const char *password = SECURE_PASSWORD;
    int i, j, hash_algo, cipher, rc;
    int length_password, length_encrypted_data, length_decrypted_data;
    char *encrypted_data, *decrypted_data;

    /* Compute length of password, including the final \0. */
    length_password = strlen (password) + 1;

    for (i = 0; i <= secure_config_crypt_hash_algo->max; i++)
    {
        hash_algo = weecrypto_get_hash_algo (
            secure_config_crypt_hash_algo->string_values[i]);
        if (hash_algo == GCRY_MD_NONE)
            continue;
        for (j = 0; j <= secure_config_crypt_cipher->max; j++)
        {
            cipher = weecrypto_get_cipher (
                secure_config_crypt_cipher->string_values[j]);
            if (cipher == GCRY_CIPHER_NONE)
                continue;

            /* Initialize data. */
            encrypted_data = NULL;
            decrypted_data = NULL;
            length_encrypted_data = 0;
            length_decrypted_data = 0;

            /*
             * Encrypt the password with a hash algo, cipher and arbitrary
             * passphrase.
             */
            rc = secure_encrypt_data (password,
                                      length_password,
                                      hash_algo,
                                      cipher,
                                      SECURE_PASSPHRASE,
                                      &encrypted_data,
                                      &length_encrypted_data);
            LONGS_EQUAL(0, rc);

            /* Decrypt the encrypted password. */
            rc = secure_decrypt_data (encrypted_data,
                                      length_encrypted_data,
                                      hash_algo,
                                      cipher,
                                      SECURE_PASSPHRASE,
                                      &decrypted_data,
                                      &length_decrypted_data);
            LONGS_EQUAL(0, rc);

            /* Check decrypted data. */
            LONGS_EQUAL(length_password, length_decrypted_data);
            STRCMP_EQUAL(password, decrypted_data);

            /* Free encrypted/decrypted data. */
            free (encrypted_data);
            free (decrypted_data);
        }
    }
}

/*
 * Test functions:
 *   secure_decrypt_data_not_decrypted
 *   secure_decrypt_data_not_decrypted_map_cb
 */

TEST(CoreSecure, DecryptDataNotDecrypted)
{
    char *value1, *value2, *value3;

    hashtable_remove_all (secure_hashtable_data);
    hashtable_remove_all (secure_hashtable_data_encrypted);

    value1 = test_secure_encrypt_base16 (SECURE_PASSPHRASE, "value1");
    CHECK(value1);
    value2 = test_secure_encrypt_base16 (SECURE_PASSPHRASE, "value2");
    CHECK(value2);
    value3 = test_secure_encrypt_base16 ("other_passphrase", "value3");
    CHECK(value3);

    /* No passphrase. */
    LONGS_EQUAL(-1, secure_decrypt_data_not_decrypted (NULL));
    LONGS_EQUAL(-1, secure_decrypt_data_not_decrypted (""));

    /* No encrypted data. */
    LONGS_EQUAL(0, secure_decrypt_data_not_decrypted (SECURE_PASSPHRASE));

    /* Names with a comma, data encrypted with another passphrase. */
    hashtable_set (secure_hashtable_data_encrypted, "name1", value1);
    hashtable_set (secure_hashtable_data_encrypted, "name,2", value2);
    hashtable_set (secure_hashtable_data_encrypted, "name3", value3);
    hashtable_set (secure_hashtable_data_encrypted, "name4", "");

    LONGS_EQUAL(0, secure_decrypt_data_not_decrypted ("wrong"));
    LONGS_EQUAL(0, secure_hashtable_data->items_count);
    LONGS_EQUAL(4, secure_hashtable_data_encrypted->items_count);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);

    LONGS_EQUAL(2, secure_decrypt_data_not_decrypted (SECURE_PASSPHRASE));
    LONGS_EQUAL(2, secure_hashtable_data->items_count);
    STRCMP_EQUAL("value1",
                 (const char *)hashtable_get (secure_hashtable_data, "name1"));
    STRCMP_EQUAL("value2",
                 (const char *)hashtable_get (secure_hashtable_data, "name,2"));
    LONGS_EQUAL(2, secure_hashtable_data_encrypted->items_count);
    STRCMP_EQUAL(value3,
                 (const char *)hashtable_get (secure_hashtable_data_encrypted,
                                              "name3"));
    CHECK(hashtable_has_key (secure_hashtable_data_encrypted, "name4"));

    LONGS_EQUAL(1, secure_decrypt_data_not_decrypted ("other_passphrase"));
    STRCMP_EQUAL("value3",
                 (const char *)hashtable_get (secure_hashtable_data, "name3"));
    LONGS_EQUAL(1, secure_hashtable_data_encrypted->items_count);

    hashtable_remove_all (secure_hashtable_data);
    hashtable_remove_all (secure_hashtable_data_encrypted);

    free (value1);
    free (value2);
    free (value3);
}

/*
 * Test functions:
 *   secure_encrypt_data
 */

TEST(CoreSecure, EncryptDataFormat)
{
    const char *password = SECURE_PASSWORD;
    int length_password, length_encrypted1, length_encrypted2;
    int hash_algo, cipher, length_hash, offset_iv;
    char *encrypted1, *encrypted2, salt_default[SECURE_KDF_SALT_SIZE];
    const unsigned char *ptr_params;

    length_password = strlen (password) + 1;
    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");
    length_hash = 32;
    offset_iv = SECURE_DATA_MAGIC_SIZE + SECURE_DATA_KDF_PARAMS_SIZE
        + SECURE_KDF_SALT_SIZE;
    memset (salt_default, 0, sizeof (salt_default));
    memcpy (salt_default, SECURE_SALT_DEFAULT, strlen (SECURE_SALT_DEFAULT));

    /* Salt enabled: random IV, salt of saved key is reused. */
    LONGS_EQUAL(0, secure_encrypt_data (password, length_password,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted1, &length_encrypted1));
    LONGS_EQUAL(0, secure_encrypt_data (password, length_password,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted2, &length_encrypted2));
    LONGS_EQUAL(offset_iv + 16 + length_hash + length_password,
                length_encrypted1);
    LONGS_EQUAL(length_encrypted1, length_encrypted2);
    MEMCMP_EQUAL(SECURE_DATA_MAGIC, encrypted1, SECURE_DATA_MAGIC_SIZE);
    ptr_params = (const unsigned char *)encrypted1 + SECURE_DATA_MAGIC_SIZE;
    LONGS_EQUAL(secure_kdf_time_cost, secure_read_int (ptr_params));
    LONGS_EQUAL(secure_kdf_memory_cost, secure_read_int (ptr_params + 4));
    LONGS_EQUAL(secure_kdf_parallelism, secure_read_int (ptr_params + 8));
    MEMCMP_EQUAL(encrypted1, encrypted2, offset_iv);
    CHECK(memcmp (salt_default,
                  encrypted1 + offset_iv - SECURE_KDF_SALT_SIZE,
                  SECURE_KDF_SALT_SIZE) != 0);
    CHECK(memcmp (encrypted1 + offset_iv, encrypted2 + offset_iv, 16) != 0);
    CHECK(memcmp (encrypted1 + offset_iv + 16, encrypted2 + offset_iv + 16,
                  length_hash + length_password) != 0);
    free (encrypted1);
    free (encrypted2);

    /* No passphrase (with a saved key). */
    CHECK(secure_kdf_key_saved.passphrase);
    encrypted1 = NULL;
    LONGS_EQUAL(-2, secure_encrypt_data (password, length_password,
                                         hash_algo, cipher, NULL,
                                         &encrypted1, &length_encrypted1));
    LONGS_EQUAL(-2, secure_encrypt_data (password, length_password,
                                         hash_algo, cipher, "",
                                         &encrypted1, &length_encrypted1));
    POINTERS_EQUAL(NULL, encrypted1);

    /* Salt disabled: default salt, IV computed from data. */
    config_file_option_set (secure_config_crypt_salt, "off", 1);
    LONGS_EQUAL(0, secure_encrypt_data (password, length_password,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted1, &length_encrypted1));
    LONGS_EQUAL(0, secure_encrypt_data ("other", 6,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted2, &length_encrypted2));
    MEMCMP_EQUAL(salt_default,
                 encrypted1 + offset_iv - SECURE_KDF_SALT_SIZE,
                 SECURE_KDF_SALT_SIZE);
    MEMCMP_EQUAL(encrypted1, encrypted2, offset_iv);
    CHECK(memcmp (encrypted1 + offset_iv, encrypted2 + offset_iv, 16) != 0);
    free (encrypted1);
    free (encrypted2);

    config_file_option_reset (secure_config_crypt_salt, 1);

    /* No data. */
    encrypted1 = NULL;
    LONGS_EQUAL(-2, secure_encrypt_data (NULL, 1,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &encrypted1, &length_encrypted1));
    LONGS_EQUAL(-2, secure_encrypt_data ("", 0,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &encrypted1, &length_encrypted1));
    POINTERS_EQUAL(NULL, encrypted1);
}

/*
 * Test functions:
 *   secure_encrypt_data (error)
 */

TEST(CoreSecure, EncryptDataError)
{
    char *encrypted, *decrypted;
    int length_encrypted, length_decrypted, hash_algo, cipher;
    int old_memory_cost;

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");

    /* Keep a last key derived, with a wrong passphrase. */
    LONGS_EQUAL(0, secure_encrypt_data (SECURE_PASSWORD,
                                        strlen (SECURE_PASSWORD) + 1,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted, &length_encrypted));
    secure_derive_key_free ();
    decrypted = NULL;
    LONGS_EQUAL(-8, secure_decrypt_data (encrypted, length_encrypted,
                                         hash_algo, cipher, "wrong",
                                         &decrypted, &length_decrypted));
    free (encrypted);
    STRCMP_EQUAL("wrong", secure_kdf_key_last.passphrase);

    /* Key cannot be derived: the last key derived is freed. */
    old_memory_cost = secure_kdf_memory_cost;
    secure_kdf_memory_cost = SECURE_KDF_MAX_MEMORY_COST + 1;
    encrypted = NULL;
    LONGS_EQUAL(-2, secure_encrypt_data (SECURE_PASSWORD,
                                         strlen (SECURE_PASSWORD) + 1,
                                         hash_algo, cipher, "wrong",
                                         &encrypted, &length_encrypted));
    POINTERS_EQUAL(NULL, encrypted);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    secure_kdf_memory_cost = old_memory_cost;
}

/*
 * Test functions:
 *   secure_encrypt_data
 *
 * With salt disabled, a known encrypted data must not reveal the hash of
 * other encrypted data.
 */

TEST(CoreSecure, EncryptDataSaltOffKeystream)
{
    const char *known = "known_value", *secret = "secret_value";
    int i, offset, length_known, length_secret, length_hash, leak;
    int length_encrypted_known, length_encrypted_secret, hash_algo, cipher;
    char *encrypted_known, *encrypted_secret, *encrypted_known2;
    char hash_known[64], hash_secret[64];

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");
    length_known = strlen (known) + 1;
    length_secret = strlen (secret) + 1;
    LONGS_EQUAL(1, weecrypto_hash (known, length_known, hash_algo,
                                   hash_known, &length_hash));
    LONGS_EQUAL(1, weecrypto_hash (secret, length_secret, hash_algo,
                                   hash_secret, &length_hash));

    config_file_option_set (secure_config_crypt_salt, "off", 1);

    LONGS_EQUAL(0, secure_encrypt_data (known, length_known,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted_known,
                                        &length_encrypted_known));
    LONGS_EQUAL(0, secure_encrypt_data (secret, length_secret,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted_secret,
                                        &length_encrypted_secret));

    /* Same data encrypted twice gives the same result. */
    LONGS_EQUAL(0, secure_encrypt_data (known, length_known,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted_known2,
                                        &length_encrypted_known));
    MEMCMP_EQUAL(encrypted_known, encrypted_known2, length_encrypted_known);

    /*
     * At any offset, XOR of the known encrypted data, its hash and the
     * secret encrypted data must not give the hash of secret.
     */
    leak = 0;
    for (offset = 0; offset + 16 <= length_encrypted_known; offset++)
    {
        for (i = 0; i < 16; i++)
        {
            if ((char)(encrypted_known[offset + i] ^ hash_known[i]
                       ^ encrypted_secret[offset + i]) != hash_secret[i])
            {
                break;
            }
        }
        if (i == 16)
            leak = 1;
    }
    LONGS_EQUAL(0, leak);

    free (encrypted_known);
    free (encrypted_known2);
    free (encrypted_secret);

    config_file_option_reset (secure_config_crypt_salt, 1);
}

/*
 * Test functions:
 *   secure_decrypt_data
 */

TEST(CoreSecure, DecryptDataOldFormat)
{
    /* Encrypted by WeeChat ≤ 4.10 (salt + hash/data, key = SHA512). */
    const char *old_format = "8CB899DD2CC1C7910EB768C96CFF4679F2F1321C39B2"
        "88E30FBE29A22E44C4E87AE8231E97C09B8496F91E8C3FEFA6EF983DEB48EB837BA"
        "9643FB3E1C193DDFF4C4A";
    char buffer[256], *decrypted;
    int length_buffer, length_decrypted, hash_algo, cipher;

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");
    length_buffer = string_base16_decode (old_format, buffer);

    decrypted = NULL;
    LONGS_EQUAL(-8, secure_decrypt_data (buffer, length_buffer,
                                         hash_algo, cipher, "wrong",
                                         &decrypted, &length_decrypted));
    POINTERS_EQUAL(NULL, decrypted);

    LONGS_EQUAL(0, secure_decrypt_data (buffer, length_buffer,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &decrypted, &length_decrypted));
    LONGS_EQUAL(strlen (SECURE_PASSWORD) + 1, length_decrypted);
    STRCMP_EQUAL(SECURE_PASSWORD, decrypted);
    free (decrypted);
}

/*
 * Test functions:
 *   secure_encrypt_data
 *   secure_decrypt_data
 *
 * Encrypted data in format of sec.conf version 2 (with Argon2id: time cost
 * = 1, memory cost = 8 KiB, parallelism = 1, and salt disabled), which must
 * always be decrypted, and must be the result of encryption with salt
 * disabled.
 */

TEST(CoreSecure, EncryptDecryptDataVersion2)
{
    const char *version2 = "5765654368617432000000010000000800000001576565"
        "436861742100000000000000003038278677B44762CBB7ADEC7937EB454FBF6FD7A"
        "E39BFC0DF9DDDD0C775FC0517FD2C45A45D3D1E053D4CF8C0D2C466DCC4F0C55F1D"
        "A294A2DEB022355494551E319E7502EC41F952BF";
    char buffer[256], *encrypted, *decrypted;
    int length_buffer, length_encrypted, length_decrypted, hash_algo, cipher;
    int old_time_cost, old_memory_cost, old_parallelism;

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");
    length_buffer = string_base16_decode (version2, buffer);

    old_time_cost = secure_kdf_time_cost;
    old_memory_cost = secure_kdf_memory_cost;
    old_parallelism = secure_kdf_parallelism;
    secure_kdf_time_cost = 1;
    secure_kdf_memory_cost = 8;
    secure_kdf_parallelism = 1;
    secure_derive_key_free ();

    /* Decrypt data. */
    decrypted = NULL;
    LONGS_EQUAL(-8, secure_decrypt_data (buffer, length_buffer,
                                         hash_algo, cipher, "wrong",
                                         &decrypted, &length_decrypted));
    POINTERS_EQUAL(NULL, decrypted);
    LONGS_EQUAL(0, secure_decrypt_data (buffer, length_buffer,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &decrypted, &length_decrypted));
    LONGS_EQUAL(strlen (SECURE_PASSWORD) + 1, length_decrypted);
    STRCMP_EQUAL(SECURE_PASSWORD, decrypted);
    free (decrypted);

    /* Encrypt data with salt disabled: same result. */
    config_file_option_set (secure_config_crypt_salt, "off", 1);
    secure_derive_key_free ();
    encrypted = NULL;
    LONGS_EQUAL(0, secure_encrypt_data (SECURE_PASSWORD,
                                        strlen (SECURE_PASSWORD) + 1,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted, &length_encrypted));
    LONGS_EQUAL(length_buffer, length_encrypted);
    MEMCMP_EQUAL(buffer, encrypted, length_buffer);
    free (encrypted);
    config_file_option_reset (secure_config_crypt_salt, 1);

    secure_derive_key_free ();
    secure_kdf_time_cost = old_time_cost;
    secure_kdf_memory_cost = old_memory_cost;
    secure_kdf_parallelism = old_parallelism;
}

/*
 * Test functions:
 *   secure_decrypt_data
 */

TEST(CoreSecure, DecryptDataInvalid)
{
    char *encrypted, *decrypted;
    unsigned char *ptr_param, param[4];
    int i, length_encrypted, length_decrypted, hash_algo, cipher;

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");

    LONGS_EQUAL(0, secure_encrypt_data (SECURE_PASSWORD,
                                        strlen (SECURE_PASSWORD) + 1,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted, &length_encrypted));

    decrypted = NULL;

    /* Buffer too short. */
    LONGS_EQUAL(-2, secure_decrypt_data (encrypted, 4,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &decrypted, &length_decrypted));
    LONGS_EQUAL(-2, secure_decrypt_data (encrypted, SECURE_DATA_MAGIC_SIZE + 2,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &decrypted, &length_decrypted));
    LONGS_EQUAL(-2, secure_decrypt_data (encrypted, 8 + 12 + 16 + 16 + 32,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &decrypted, &length_decrypted));

    /* Wrong passphrase: the key is not saved, it is the last key derived. */
    secure_derive_key_free ();
    LONGS_EQUAL(-8, secure_decrypt_data (encrypted, length_encrypted,
                                         hash_algo, cipher, "wrong",
                                         &decrypted, &length_decrypted));
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    STRCMP_EQUAL("wrong", secure_kdf_key_last.passphrase);
    LONGS_EQUAL(-8, secure_decrypt_data (encrypted, length_encrypted,
                                         hash_algo, cipher, "wrong",
                                         &decrypted, &length_decrypted));
    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);
    secure_derive_key_free_last ();
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);

    /*
     * Invalid parameters of Argon2id (time cost, memory cost, parallelism):
     * zero, too high (the key is not derived) and negative.
     */
    for (i = 0; i < 3; i++)
    {
        ptr_param = (unsigned char *)encrypted + SECURE_DATA_MAGIC_SIZE
            + (i * 4);
        memcpy (param, ptr_param, 4);
        secure_write_int (ptr_param, 0);
        LONGS_EQUAL(-3, secure_decrypt_data (encrypted, length_encrypted,
                                             hash_algo, cipher,
                                             SECURE_PASSPHRASE,
                                             &decrypted, &length_decrypted));
        secure_write_int (ptr_param, 0x7FFFFFFF);
        LONGS_EQUAL(-3, secure_decrypt_data (encrypted, length_encrypted,
                                             hash_algo, cipher,
                                             SECURE_PASSPHRASE,
                                             &decrypted, &length_decrypted));
        ptr_param[0] = 0xFF;
        LONGS_EQUAL(-3, secure_decrypt_data (encrypted, length_encrypted,
                                             hash_algo, cipher,
                                             SECURE_PASSPHRASE,
                                             &decrypted, &length_decrypted));
        memcpy (ptr_param, param, 4);
    }
    POINTERS_EQUAL(NULL, decrypted);

    POINTERS_EQUAL(NULL, secure_kdf_key_saved.passphrase);

    /* Valid data: the key is saved. */
    LONGS_EQUAL(0, secure_decrypt_data (encrypted, length_encrypted,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &decrypted, &length_decrypted));
    STRCMP_EQUAL(SECURE_PASSWORD, decrypted);
    STRCMP_EQUAL(SECURE_PASSPHRASE, secure_kdf_key_saved.passphrase);
    POINTERS_EQUAL(NULL, secure_kdf_key_last.passphrase);
    free (decrypted);

    free (encrypted);
}

/*
 * Test functions:
 *   secure_decrypt_data (decrypted data is not a string)
 */

TEST(CoreSecure, DecryptDataNotString)
{
    char *encrypted, *decrypted;
    int length_encrypted, length_decrypted, hash_algo, cipher;

    hash_algo = weecrypto_get_hash_algo ("sha256");
    cipher = weecrypto_get_cipher ("aes256");

    /* Data without final '\0'. */
    encrypted = NULL;
    LONGS_EQUAL(0, secure_encrypt_data ("abc", 3,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted, &length_encrypted));
    CHECK(encrypted);
    decrypted = NULL;
    LONGS_EQUAL(-9, secure_decrypt_data (encrypted, length_encrypted,
                                         hash_algo, cipher, SECURE_PASSPHRASE,
                                         &decrypted, &length_decrypted));
    POINTERS_EQUAL(NULL, decrypted);
    STRCMP_EQUAL("not a string", secure_decrypt_error[8]);
    free (encrypted);

    /* Data with final '\0'. */
    encrypted = NULL;
    LONGS_EQUAL(0, secure_encrypt_data ("abc", 4,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &encrypted, &length_encrypted));
    CHECK(encrypted);
    LONGS_EQUAL(0, secure_decrypt_data (encrypted, length_encrypted,
                                        hash_algo, cipher, SECURE_PASSPHRASE,
                                        &decrypted, &length_decrypted));
    LONGS_EQUAL(4, length_decrypted);
    STRCMP_EQUAL("abc", decrypted);
    free (decrypted);
    free (encrypted);
}
