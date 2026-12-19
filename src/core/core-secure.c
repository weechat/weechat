/*
 * SPDX-FileCopyrightText: 2013-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Secured data */

#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <gcrypt.h>
#include <argon2.h>

#include "weechat.h"
#include "core-config-file.h"
#include "core-crypto.h"
#include "core-hashtable.h"
#include "core-hook.h"
#include "core-secure.h"
#include "core-secure-config.h"
#include "core-string.h"
#include "../gui/gui-chat.h"
#include "../plugins/plugin.h"

/* The passphrase used to encrypt/decrypt data */
char *secure_passphrase = NULL;

/* Decrypted data */
struct t_hashtable *secure_hashtable_data = NULL;

/* Data still encrypted (if passphrase not set) */
struct t_hashtable *secure_hashtable_data_encrypted = NULL;

char *secure_decrypt_error[] = { "memory", "buffer", "key derivation",
                                 "cipher", "setkey", "decrypt", "hash",
                                 "hash mismatch", "not a string" };

/* Used only when reading sec.conf: 1 if flag __passphrase__ is enabled */
int secure_data_encrypted = 0;

/* Parameters of Argon2id used to encrypt data */
int secure_kdf_time_cost = SECURE_KDF_TIME_COST;
int secure_kdf_memory_cost = SECURE_KDF_MEMORY_COST;
int secure_kdf_parallelism = SECURE_KDF_PARALLELISM;

/* Key derived with Argon2id, known to be valid (right passphrase) */
struct t_secure_kdf_key secure_kdf_key_saved;

/*
 * Last key derived with Argon2id, not known to be valid (the passphrase may
 * be wrong): kept only while reading sec.conf or decrypting data with
 * command /secure decrypt.
 */
struct t_secure_kdf_key secure_kdf_key_last;

/*
 * Pointer to function memset, volatile so that the C compiler cannot remove
 * the wipe of memory freed or not used just after.
 */
void *(*volatile secure_memset) (void *, int, size_t) = &memset;

/* Context to decrypt data still encrypted */
struct t_secure_decrypt_not_decrypted
{
    const char *passphrase;            /* passphrase used to decrypt data   */
    int hash_algo;                     /* hash algorithm                    */
    int cipher;                        /* cipher                            */
    int num_ok;                        /* number of data decrypted          */
};


/*
 * Wipe a memory area containing a secret (passphrase, key, decrypted
 * data...).
 */

void
secure_wipe (void *pointer, size_t size)
{
    if (pointer && (size > 0))
        secure_memset (pointer, 0, size);
}

/*
 * Derive a key from salt + passphrase (using a hash).
 *
 * This key is used only to decrypt data stored in the old format (without
 * SECURE_DATA_MAGIC at the beginning).
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
secure_derive_key (const char *salt, const char *passphrase,
                   unsigned char *key, int length_key)
{
    char *buffer, hash[512 / 8];
    int length, length_hash;

    if (!salt || !passphrase || !key || (length_key < 1))
        return 0;

    memset (key, 0, length_key);

    length = SECURE_SALT_SIZE + strlen (passphrase);
    buffer = malloc (length);
    if (!buffer)
        return 0;

    /* Build a buffer with salt + passphrase. */
    memcpy (buffer, salt, SECURE_SALT_SIZE);
    memcpy (buffer + SECURE_SALT_SIZE, passphrase, strlen (passphrase));

    /* Compute hash of buffer. */
    if (!weecrypto_hash (buffer, length, GCRY_MD_SHA512, hash, &length_hash))
    {
        secure_wipe (buffer, length);
        free (buffer);
        return 0;
    }

    /* Copy beginning of hash (or full hash) in the key. */
    memcpy (key, hash,
            (length_hash > length_key) ? length_key : length_hash);

    secure_wipe (hash, sizeof (hash));
    secure_wipe (buffer, length);
    free (buffer);

    return 1;
}

/*
 * Write an integer (from 0 to 2^31-1) in a buffer, on 4 bytes (big-endian).
 */

void
secure_write_int (unsigned char *buffer, int value)
{
    buffer[0] = (value >> 24) & 0xFF;
    buffer[1] = (value >> 16) & 0xFF;
    buffer[2] = (value >> 8) & 0xFF;
    buffer[3] = value & 0xFF;
}

/*
 * Read an integer stored on 4 bytes (big-endian) in a buffer.
 *
 * Return the integer read, -1 if it is greater than 2^31-1.
 */

int
secure_read_int (const unsigned char *buffer)
{
    if (buffer[0] & 0x80)
        return -1;

    return (buffer[0] << 24) | (buffer[1] << 16) | (buffer[2] << 8)
        | buffer[3];
}

/*
 * Free a stored key derived with Argon2id (and wipe the key and the
 * passphrase used to derive it).
 */

void
secure_kdf_key_free (struct t_secure_kdf_key *kdf_key)
{
    if (!kdf_key)
        return;

    if (kdf_key->passphrase)
    {
        secure_wipe (kdf_key->passphrase, strlen (kdf_key->passphrase));
        free (kdf_key->passphrase);
    }
    kdf_key->passphrase = NULL;
    kdf_key->time_cost = 0;
    kdf_key->memory_cost = 0;
    kdf_key->parallelism = 0;
    secure_wipe (kdf_key->salt, sizeof (kdf_key->salt));
    secure_wipe (kdf_key->key, sizeof (kdf_key->key));
}

/*
 * Store a key derived with Argon2id (with the salt, passphrase and parameters
 * used to derive it).
 */

void
secure_kdf_key_set (struct t_secure_kdf_key *kdf_key,
                    const char *salt, const char *passphrase,
                    int time_cost, int memory_cost, int parallelism,
                    const unsigned char *key)
{
    if (!kdf_key || !salt || !passphrase || !key)
        return;

    secure_kdf_key_free (kdf_key);

    kdf_key->passphrase = strdup (passphrase);
    if (!kdf_key->passphrase)
        return;
    kdf_key->time_cost = time_cost;
    kdf_key->memory_cost = memory_cost;
    kdf_key->parallelism = parallelism;
    memcpy (kdf_key->salt, salt, SECURE_KDF_SALT_SIZE);
    memcpy (kdf_key->key, key, SECURE_KDF_KEY_SIZE);
}

/*
 * Copy a stored key derived with Argon2id in "key" if it was derived with the
 * same salt, passphrase and parameters.
 *
 * Return:
 *   1: key copied
 *   0: no key stored, or key derived with another salt, passphrase or
 *      parameters
 */

int
secure_kdf_key_get (struct t_secure_kdf_key *kdf_key,
                    const char *salt, const char *passphrase,
                    int time_cost, int memory_cost, int parallelism,
                    unsigned char *key)
{
    if (!kdf_key || !kdf_key->passphrase || !salt || !passphrase || !key)
        return 0;

    if ((time_cost != kdf_key->time_cost)
        || (memory_cost != kdf_key->memory_cost)
        || (parallelism != kdf_key->parallelism)
        || (memcmp (kdf_key->salt, salt, SECURE_KDF_SALT_SIZE) != 0)
        || (strcmp (kdf_key->passphrase, passphrase) != 0))
    {
        return 0;
    }

    memcpy (key, kdf_key->key, SECURE_KDF_KEY_SIZE);
    return 1;
}

/*
 * Derive a key from salt + passphrase, using Argon2id.
 *
 * The salt has SECURE_KDF_SALT_SIZE bytes; parameters of Argon2id are:
 *   - time_cost: number of iterations
 *   - memory_cost: memory used, in KiB
 *   - parallelism: number of lanes.
 *
 * The key (SECURE_KDF_KEY_SIZE bytes) is stored in "key": the first half is
 * the key for the cipher and the second half is the key used to compute the
 * initialization vector when salt is disabled.
 *
 * If the key was saved with function secure_derive_key_save, or if it is the
 * last key derived (same salt, passphrase and parameters), it is returned
 * without being derived again.
 *
 * The key derived is stored as the last key derived, until it is saved with
 * function secure_derive_key_save or freed with function
 * secure_derive_key_free_last, so that data encrypted with the same salt and
 * parameters but a wrong passphrase does not derive the key again.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
secure_derive_key_argon2 (const char *salt, const char *passphrase,
                          int time_cost, int memory_cost, int parallelism,
                          unsigned char *key)
{
    if (!salt || !passphrase || !passphrase[0] || !key
        || (time_cost < 1) || (time_cost > SECURE_KDF_MAX_TIME_COST)
        || (memory_cost < 1) || (memory_cost > SECURE_KDF_MAX_MEMORY_COST)
        || (parallelism < 1) || (parallelism > SECURE_KDF_MAX_PARALLELISM))
    {
        return 0;
    }

    if (secure_kdf_key_get (&secure_kdf_key_saved, salt, passphrase,
                            time_cost, memory_cost, parallelism, key)
        || secure_kdf_key_get (&secure_kdf_key_last, salt, passphrase,
                               time_cost, memory_cost, parallelism, key))
    {
        return 1;
    }

    if (argon2id_hash_raw ((uint32_t)time_cost, (uint32_t)memory_cost,
                           (uint32_t)parallelism,
                           passphrase, strlen (passphrase),
                           salt, SECURE_KDF_SALT_SIZE,
                           key, SECURE_KDF_KEY_SIZE) != ARGON2_OK)
    {
        secure_wipe (key, SECURE_KDF_KEY_SIZE);
        return 0;
    }

    secure_kdf_key_set (&secure_kdf_key_last, salt, passphrase,
                        time_cost, memory_cost, parallelism, key);

    return 1;
}

/*
 * Save a key derived with Argon2id in memory (with the salt, passphrase and
 * parameters used to derive it), so that it is not derived again for each
 * data encrypted or decrypted with the same salt, passphrase and parameters.
 *
 * The last key derived is freed.
 *
 * This function must be called only when the key is known to be valid: after
 * data was encrypted, or decrypted with a hash matching the data (so that a
 * wrong passphrase is never saved).
 */

void
secure_derive_key_save (const char *salt, const char *passphrase,
                        int time_cost, int memory_cost, int parallelism,
                        const unsigned char *key)
{
    if (!salt || !passphrase || !key)
        return;

    secure_kdf_key_set (&secure_kdf_key_saved, salt, passphrase,
                        time_cost, memory_cost, parallelism, key);
    secure_kdf_key_free (&secure_kdf_key_last);
}

/*
 * Free the last key derived (and wipe the passphrase used to derive it, which
 * may be wrong).
 *
 * This function is called after sec.conf is read or reloaded, after data is
 * decrypted with command /secure decrypt, and when data cannot be encrypted.
 */

void
secure_derive_key_free_last (void)
{
    secure_kdf_key_free (&secure_kdf_key_last);
}

/*
 * Free the key saved in memory and the last key derived (and wipe the
 * passphrase used to derive them).
 */

void
secure_derive_key_free (void)
{
    secure_kdf_key_free (&secure_kdf_key_saved);
    secure_kdf_key_free (&secure_kdf_key_last);
}

/*
 * Encrypt data using a hash algorithm + cipher + passphrase.
 *
 * The following actions are performed:
 *   1. derive a key from the passphrase and salt, using Argon2id: the salt
 *      is random if salt is enabled (the salt of the saved key is reused if
 *      the key was derived with the same passphrase and parameters), or the
 *      default salt otherwise
 *   2. compute hash of data
 *   3. store hash + data in a buffer
 *   4. compute the initialization vector (IV): random if salt is enabled,
 *      HMAC of hash + data otherwise (so that output is always the same)
 *   5. encrypt the buffer (hash + data), using the key and IV
 *   6. return magic + parameters + salt + IV + encrypted hash/data
 *
 * Output buffer has following content:
 * - magic (8 bytes: SECURE_DATA_MAGIC)
 * - parameters of Argon2id (12 bytes): time cost, memory cost (in KiB) and
 *   parallelism, each one on 4 bytes (big-endian)
 * - salt (16 bytes, used to derive a key from the passphrase)
 * - IV (size of a cipher block: 16 bytes for AES)
 * - encrypted hash(data) + data
 *
 * So it looks like:
 *
 * +---------+----------+----------+----------+----------+----------------+
 * |  magic  |  params  |   salt   |    IV    |   hash   |      data      |
 * +---------+----------+----------+----------+----------+----------------+
 * \_ _ _ _ /\_ _ _ _ _/\_ _ _ _ _/\_ _ _ _ _/\_ _ _ _ _/\_ _ _ _ _ _ _ _/
 *  8 bytes   12 bytes   16 bytes   16 bytes   N bytes   variable length
 *                                            \_ _ _ _ _ _ _ _ _ _ _ _ _ _/
 *                                                   encrypted data
 *
 * Return:
 *     0: OK
 *    -1: not enough memory
 *    -2: key derive error (or empty data or passphrase, invalid key/IV size,
 *        or IV computation error)
 *    -3: compute hash error
 *    -4: cipher open error
 *    -5: setkey or setiv error
 *    -6: encrypt error
 */

int
secure_encrypt_data (const char *data, int length_data,
                     int hash_algo, int cipher, const char *passphrase,
                     char **encrypted, int *length_encrypted)
{
    int rc, length_salt, length_hash, length_hash_data, length_key;
    int length_iv, length_header, hd_md_opened, hd_cipher_opened;
    gcry_md_hd_t *hd_md;
    gcry_cipher_hd_t *hd_cipher;
    char salt[SECURE_KDF_SALT_SIZE], salt_default[SECURE_KDF_SALT_SIZE];
    unsigned char *ptr_hash, key[SECURE_KDF_KEY_SIZE];
    unsigned char iv[SECURE_IV_HMAC_SIZE], *hash_and_data, *ptr_encrypted;

    if (!data || (length_data < 1) || !passphrase || !passphrase[0])
        return -2;

    rc = -1;

    hd_md = NULL;
    hd_md_opened = 0;
    hd_cipher = NULL;
    hd_cipher_opened = 0;
    hash_and_data = NULL;
    length_hash_data = 0;

    hd_md = malloc (sizeof (gcry_md_hd_t));
    if (!hd_md)
        return -1;
    hd_cipher = malloc (sizeof (gcry_cipher_hd_t));
    if (!hd_cipher)
    {
        free (hd_md);
        return -1;
    }

    /* Derive a key from the passphrase. */
    length_key = gcry_cipher_get_algo_keylen (cipher);
    length_iv = gcry_cipher_get_algo_blklen (cipher);
    if ((length_key < 1) || (length_key > SECURE_KDF_KEY_SIZE / 2)
        || (length_iv < 1) || (length_iv > (int)sizeof (iv)))
    {
        rc = -2;
        goto encrypt_end;
    }
    memset (salt_default, 0, SECURE_KDF_SALT_SIZE);
    length_salt = strlen (SECURE_SALT_DEFAULT);
    memcpy (salt_default, SECURE_SALT_DEFAULT,
            (length_salt <= SECURE_KDF_SALT_SIZE) ?
            length_salt : SECURE_KDF_SALT_SIZE);
    if (CONFIG_BOOLEAN(secure_config_crypt_salt))
    {
        /*
         * Reuse the random salt of the saved key (if derived with the same
         * passphrase and parameters), so that the key is not derived for
         * each data.
         */
        if (secure_kdf_key_saved.passphrase
            && (secure_kdf_key_saved.time_cost == secure_kdf_time_cost)
            && (secure_kdf_key_saved.memory_cost == secure_kdf_memory_cost)
            && (secure_kdf_key_saved.parallelism == secure_kdf_parallelism)
            && (strcmp (secure_kdf_key_saved.passphrase, passphrase) == 0)
            && (memcmp (secure_kdf_key_saved.salt, salt_default,
                        SECURE_KDF_SALT_SIZE) != 0))
        {
            memcpy (salt, secure_kdf_key_saved.salt, SECURE_KDF_SALT_SIZE);
        }
        else
        {
            gcry_randomize (salt, SECURE_KDF_SALT_SIZE, GCRY_STRONG_RANDOM);
        }
    }
    else
    {
        memcpy (salt, salt_default, SECURE_KDF_SALT_SIZE);
    }
    if (!secure_derive_key_argon2 (salt, passphrase, secure_kdf_time_cost,
                                   secure_kdf_memory_cost,
                                   secure_kdf_parallelism, key))
    {
        rc = -2;
        goto encrypt_end;
    }

    /* Compute hash of data. */
    if (gcry_md_open (hd_md, hash_algo, 0) != 0)
    {
        rc = -3;
        goto encrypt_end;
    }
    hd_md_opened = 1;
    length_hash = gcry_md_get_algo_dlen (hash_algo);
    gcry_md_write (*hd_md, data, length_data);
    ptr_hash = gcry_md_read (*hd_md, hash_algo);
    if (!ptr_hash)
    {
        rc = -3;
        goto encrypt_end;
    }

    /* Build a buffer with hash + data. */
    length_hash_data = length_hash + length_data;
    hash_and_data = malloc (length_hash_data);
    if (!hash_and_data)
        goto encrypt_end;
    memcpy (hash_and_data, ptr_hash, length_hash);
    memcpy (hash_and_data + length_hash, data, length_data);

    /* Compute the initialization vector. */
    if (CONFIG_BOOLEAN(secure_config_crypt_salt))
    {
        gcry_create_nonce (iv, length_iv);
    }
    else if (!weecrypto_hmac (key + (SECURE_KDF_KEY_SIZE / 2),
                              SECURE_KDF_KEY_SIZE / 2,
                              hash_and_data, length_hash_data, GCRY_MD_SHA512,
                              iv, NULL))
    {
        rc = -2;
        goto encrypt_end;
    }

    /* Encrypt hash + data. */
    if (gcry_cipher_open (hd_cipher, cipher, GCRY_CIPHER_MODE_CFB, 0) != 0)
    {
        rc = -4;
        goto encrypt_end;
    }
    hd_cipher_opened = 1;
    if ((gcry_cipher_setkey (*hd_cipher, key, length_key) != 0)
        || (gcry_cipher_setiv (*hd_cipher, iv, length_iv) != 0))
    {
        rc = -5;
        goto encrypt_end;
    }
    if (gcry_cipher_encrypt (*hd_cipher, hash_and_data, length_hash_data,
                             NULL, 0) != 0)
    {
        rc = -6;
        goto encrypt_end;
    }

    /*
     * Create buffer and copy magic + parameters + salt + IV + encrypted
     * hash/data into this buffer.
     */
    length_header = SECURE_DATA_MAGIC_SIZE + SECURE_DATA_KDF_PARAMS_SIZE
        + SECURE_KDF_SALT_SIZE + length_iv;
    *length_encrypted = length_header + length_hash_data;
    *encrypted = malloc (*length_encrypted);
    if (!*encrypted)
        goto encrypt_end;
    ptr_encrypted = (unsigned char *)*encrypted;
    memcpy (ptr_encrypted, SECURE_DATA_MAGIC, SECURE_DATA_MAGIC_SIZE);
    ptr_encrypted += SECURE_DATA_MAGIC_SIZE;
    secure_write_int (ptr_encrypted, secure_kdf_time_cost);
    secure_write_int (ptr_encrypted + 4, secure_kdf_memory_cost);
    secure_write_int (ptr_encrypted + 8, secure_kdf_parallelism);
    ptr_encrypted += SECURE_DATA_KDF_PARAMS_SIZE;
    memcpy (ptr_encrypted, salt, SECURE_KDF_SALT_SIZE);
    ptr_encrypted += SECURE_KDF_SALT_SIZE;
    memcpy (ptr_encrypted, iv, length_iv);
    memcpy (*encrypted + length_header, hash_and_data, length_hash_data);

    secure_derive_key_save (salt, passphrase, secure_kdf_time_cost,
                            secure_kdf_memory_cost, secure_kdf_parallelism,
                            key);

    rc = 0;

encrypt_end:
    if (hd_md)
    {
        if (hd_md_opened)
            gcry_md_close (*hd_md);
        free (hd_md);
    }
    if (hd_cipher)
    {
        if (hd_cipher_opened)
            gcry_cipher_close (*hd_cipher);
        free (hd_cipher);
    }
    if (hash_and_data)
    {
        secure_wipe (hash_and_data, length_hash_data);
        free (hash_and_data);
    }
    secure_wipe (key, sizeof (key));
    secure_wipe (iv, sizeof (iv));

    /* The key derived is not saved: do not keep it as the last key. */
    if (rc != 0)
        secure_derive_key_free_last ();

    return rc;
}

/*
 * Decrypt data using a hash algorithm + cipher + passphrase.
 *
 * The buffer must contain (see function secure_encrypt_data):
 * - magic (8 bytes: SECURE_DATA_MAGIC)
 * - parameters of Argon2id (12 bytes): time cost, memory cost (in KiB) and
 *   parallelism, each one on 4 bytes (big-endian)
 * - salt (16 bytes, used to derive a key from the passphrase)
 * - IV (size of a cipher block: 16 bytes for AES)
 * - encrypted hash(data) + data
 *
 * Data encrypted by older versions has no magic, no parameters and no IV
 * (the IV is zero), the salt has 8 bytes and the key is a single hash of
 * salt + passphrase.
 *
 * The following actions are performed:
 *   1. check length of buffer (it must have at least magic + parameters +
 *      salt + IV + hash + some data, or salt + hash + some data for data
 *      encrypted by older versions)
 *   2. derive a key from the passphrase using salt (and parameters of
 *      Argon2id)
 *   3. decrypt hash + data in a buffer
 *   4. compute hash of decrypted data
 *   5. check that decrypted hash is equal to hash of data
 *   6. check that decrypted data is a string (ending with '\0')
 *   7. return decrypted data
 *
 * Return:
 *    0: OK
 *   -1: not enough memory
 *   -2: buffer is not long enough
 *   -3: key derive error (or invalid key size, or invalid parameters of
 *       Argon2id)
 *   -4: cipher open error
 *   -5: setkey or setiv error
 *   -6: decrypt error
 *   -7: compute hash error
 *   -8: hash does not match the decrypted data
 *   -9: decrypted data is not a string (it does not end with '\0')
 *
 * Note: when adding a return code, change the array "secure_decrypt_error"
 * accordingly.
 */

int
secure_decrypt_data (const char *buffer, int length_buffer,
                     int hash_algo, int cipher, const char *passphrase,
                     char **decrypted, int *length_decrypted)
{
    int rc, length_hash, length_key, length_iv, length_hash_data;
    int old_format, offset_salt, offset_iv, offset_hash_data;
    int time_cost, memory_cost, parallelism, hd_md_opened, hd_cipher_opened;
    gcry_md_hd_t *hd_md;
    gcry_cipher_hd_t *hd_cipher;
    const char *ptr_salt, *ptr_iv, *ptr_hash_data;
    const unsigned char *ptr_params;
    unsigned char *ptr_hash, key[SECURE_KDF_KEY_SIZE], *decrypted_hash_data;

    rc = -1;

    /* Check length of buffer. */
    length_hash = gcry_md_get_algo_dlen (hash_algo);
    length_key = gcry_cipher_get_algo_keylen (cipher);
    length_iv = gcry_cipher_get_algo_blklen (cipher);
    if ((length_key < 1) || (length_key > SECURE_KDF_KEY_SIZE / 2)
        || (length_iv < 1))
    {
        return -3;
    }
    old_format = ((length_buffer < SECURE_DATA_MAGIC_SIZE)
                  || (memcmp (buffer, SECURE_DATA_MAGIC,
                              SECURE_DATA_MAGIC_SIZE) != 0));
    if (old_format)
    {
        offset_salt = 0;
        offset_iv = -1;
        offset_hash_data = SECURE_SALT_SIZE;
    }
    else
    {
        offset_salt = SECURE_DATA_MAGIC_SIZE + SECURE_DATA_KDF_PARAMS_SIZE;
        offset_iv = offset_salt + SECURE_KDF_SALT_SIZE;
        offset_hash_data = offset_iv + length_iv;
    }
    if (length_buffer <= offset_hash_data + length_hash)
        return -2;
    ptr_salt = buffer + offset_salt;
    ptr_iv = (offset_iv >= 0) ? buffer + offset_iv : NULL;
    ptr_hash_data = buffer + offset_hash_data;
    length_hash_data = length_buffer - offset_hash_data;
    time_cost = 0;
    memory_cost = 0;
    parallelism = 0;
    if (!old_format)
    {
        ptr_params = (const unsigned char *)buffer + SECURE_DATA_MAGIC_SIZE;
        time_cost = secure_read_int (ptr_params);
        memory_cost = secure_read_int (ptr_params + 4);
        parallelism = secure_read_int (ptr_params + 8);
    }

    hd_md = NULL;
    hd_md_opened = 0;
    hd_cipher = NULL;
    hd_cipher_opened = 0;
    decrypted_hash_data = NULL;

    hd_md = malloc (sizeof (gcry_md_hd_t));
    if (!hd_md)
        return rc;
    hd_cipher = malloc (sizeof (gcry_cipher_hd_t));
    if (!hd_cipher)
    {
        free (hd_md);
        return rc;
    }

    /* Derive a key from the passphrase. */
    if ((old_format
         && !secure_derive_key (ptr_salt, passphrase, key, length_key))
        || (!old_format
            && !secure_derive_key_argon2 (ptr_salt, passphrase, time_cost,
                                          memory_cost, parallelism, key)))
    {
        rc = -3;
        goto decrypt_end;
    }

    /* Decrypt hash + data. */
    decrypted_hash_data = malloc (length_hash_data);
    if (!decrypted_hash_data)
        goto decrypt_end;
    if (gcry_cipher_open (hd_cipher, cipher, GCRY_CIPHER_MODE_CFB, 0) != 0)
    {
        rc = -4;
        goto decrypt_end;
    }
    hd_cipher_opened = 1;
    if ((gcry_cipher_setkey (*hd_cipher, key, length_key) != 0)
        || (ptr_iv
            && (gcry_cipher_setiv (*hd_cipher, ptr_iv, length_iv) != 0)))
    {
        rc = -5;
        goto decrypt_end;
    }
    if (gcry_cipher_decrypt (*hd_cipher,
                             decrypted_hash_data,
                             length_hash_data,
                             ptr_hash_data,
                             length_hash_data) != 0)
    {
        rc = -6;
        goto decrypt_end;
    }

    /* Check if hash is OK for decrypted data. */
    if (gcry_md_open (hd_md, hash_algo, 0) != 0)
    {
        rc = -7;
        goto decrypt_end;
    }
    hd_md_opened = 1;
    gcry_md_write (*hd_md, decrypted_hash_data + length_hash,
                   length_hash_data - length_hash);
    ptr_hash = gcry_md_read (*hd_md, hash_algo);
    if (!ptr_hash)
    {
        rc = -7;
        goto decrypt_end;
    }
    if (memcmp (ptr_hash, decrypted_hash_data, length_hash) != 0)
    {
        rc = -8;
        goto decrypt_end;
    }

    /* Check that decrypted data is a string. */
    if (decrypted_hash_data[length_hash_data - 1] != '\0')
    {
        rc = -9;
        goto decrypt_end;
    }

    /* Return the decrypted data. */
    *length_decrypted = length_hash_data - length_hash;
    *decrypted = malloc (*length_decrypted);
    if (!*decrypted)
        goto decrypt_end;

    memcpy (*decrypted, decrypted_hash_data + length_hash, *length_decrypted);

    /* The passphrase is valid: save the key for next data. */
    if (!old_format)
    {
        secure_derive_key_save (ptr_salt, passphrase, time_cost, memory_cost,
                                parallelism, key);
    }

    rc = 0;

decrypt_end:
    if (hd_md)
    {
        if (hd_md_opened)
            gcry_md_close (*hd_md);
        free (hd_md);
    }
    if (hd_cipher)
    {
        if (hd_cipher_opened)
            gcry_cipher_close (*hd_cipher);
        free (hd_cipher);
    }
    if (decrypted_hash_data)
    {
        secure_wipe (decrypted_hash_data, length_hash_data);
        free (decrypted_hash_data);
    }
    secure_wipe (key, sizeof (key));

    return rc;
}

/*
 * Decrypt a data still encrypted (callback called for each data still
 * encrypted).
 *
 * If the data is decrypted, it is added in hashtable "secure_hashtable_data",
 * removed from hashtable "secure_hashtable_data_encrypted", and the counter
 * of decrypted data is incremented.
 *
 * If the data cannot be decrypted for another reason than a wrong passphrase
 * (for example invalid parameters of Argon2id), an error is displayed.
 */

void
secure_decrypt_data_not_decrypted_map_cb (void *data,
                                          struct t_hashtable *hashtable,
                                          const void *key, const void *value)
{
    struct t_secure_decrypt_not_decrypted *ctx;
    char *buffer, *decrypted;
    int length_buffer, length_decrypted, rc;

    /* Make C compiler happy. */
    (void) hashtable;

    ctx = (struct t_secure_decrypt_not_decrypted *)data;

    if (!value || !((const char *)value)[0])
        return;

    buffer = malloc (strlen ((const char *)value) + 1);
    if (!buffer)
        return;

    length_buffer = string_base16_decode ((const char *)value, buffer);
    decrypted = NULL;
    length_decrypted = 0;
    rc = secure_decrypt_data (
        buffer,
        length_buffer,
        ctx->hash_algo,
        ctx->cipher,
        ctx->passphrase,
        &decrypted,
        &length_decrypted);
    if ((rc == 0) && decrypted)
    {
        hashtable_set (secure_hashtable_data, (const char *)key, decrypted);
        hashtable_remove (secure_hashtable_data_encrypted, (const char *)key);
        ctx->num_ok++;
    }
    else if ((rc < 0) && (rc != -8))
    {
        gui_chat_printf (NULL,
                         _("%sFailed to decrypt data \"%s\" "
                           "(decrypt error: %s)"),
                         gui_chat_prefix[GUI_CHAT_PREFIX_ERROR],
                         (const char *)key,
                         secure_decrypt_error[(rc * -1) - 1]);
    }
    free (decrypted);
    free (buffer);
}

/*
 * Decrypt data still encrypted (data that could not be decrypted when reading
 * secured data configuration file, for example because no passphrase was
 * given or because the passphrase was wrong).
 *
 * Errors other than a wrong passphrase are displayed for each data that
 * cannot be decrypted, and the last key derived is freed at the end.
 *
 * Return:
 *   >= 0: number of decrypted data (0 if the passphrase is wrong)
 *     -1: no passphrase
 *     -2: unsupported hash algorithm
 *     -3: unsupported cipher
 */

int
secure_decrypt_data_not_decrypted (const char *passphrase)
{
    struct t_secure_decrypt_not_decrypted ctx;
    struct t_hashtable *data_encrypted;

    /* We need a passphrase to decrypt data! */
    if (!passphrase || !passphrase[0])
        return -1;

    ctx.hash_algo = weecrypto_get_hash_algo (
        config_file_option_string (secure_config_crypt_hash_algo));
    if (ctx.hash_algo == GCRY_MD_NONE)
        return -2;

    ctx.cipher = weecrypto_get_cipher (
        config_file_option_string (secure_config_crypt_cipher));
    if (ctx.cipher == GCRY_CIPHER_NONE)
        return -3;

    ctx.passphrase = passphrase;
    ctx.num_ok = 0;

    /*
     * Use a copy of the hashtable, because decrypted data is removed from
     * the hashtable during the loop.
     */
    data_encrypted = hashtable_dup (secure_hashtable_data_encrypted);
    if (data_encrypted)
    {
        hashtable_map (data_encrypted,
                       &secure_decrypt_data_not_decrypted_map_cb, &ctx);
        hashtable_free (data_encrypted);
    }

    secure_derive_key_free_last ();

    return ctx.num_ok;
}

/*
 * Initialize secured data.
 *
 * Return:
 *   1: OK
 *   0: error
 */

int
secure_init (void)
{
    char *ptr_phrase;

    /* Try to read passphrase (if not set) from env var "WEECHAT_PASSPHRASE". */
    if (!secure_passphrase)
    {
        ptr_phrase = getenv (SECURE_ENV_PASSPHRASE);
        if (ptr_phrase)
        {
            if (ptr_phrase[0])
                secure_passphrase = strdup (ptr_phrase);
            unsetenv (SECURE_ENV_PASSPHRASE);
        }
    }

    secure_hashtable_data = hashtable_new (32,
                                           WEECHAT_HASHTABLE_STRING,
                                           WEECHAT_HASHTABLE_STRING,
                                           NULL, NULL);
    if (!secure_hashtable_data)
        return 0;

    secure_hashtable_data_encrypted = hashtable_new (32,
                                                     WEECHAT_HASHTABLE_STRING,
                                                     WEECHAT_HASHTABLE_STRING,
                                                     NULL, NULL);
    if (!secure_hashtable_data_encrypted)
    {
        hashtable_free (secure_hashtable_data);
        return 0;
    }

    return 1;
}

/*
 * Free all allocated data.
 */

void
secure_end (void)
{
    if (secure_passphrase)
    {
        free (secure_passphrase);
        secure_passphrase = NULL;
    }
    secure_derive_key_free ();
    if (secure_hashtable_data)
    {
        hashtable_free (secure_hashtable_data);
        secure_hashtable_data = NULL;
    }
    if (secure_hashtable_data_encrypted)
    {
        hashtable_free (secure_hashtable_data_encrypted);
        secure_hashtable_data_encrypted = NULL;
    }
}
