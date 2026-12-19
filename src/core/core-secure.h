/*
 * SPDX-FileCopyrightText: 2013-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_SECURE_H
#define WEECHAT_SECURE_H

#include <time.h>

#define SECURE_ENV_PASSPHRASE        "WEECHAT_PASSPHRASE"
#define SECURE_PASSPHRASE_MAX_LENGTH 4096
#define SECURE_SALT_DEFAULT          "WeeChat!"
#define SECURE_DATA_PASSPHRASE_FLAG  "__passphrase__"
#define SECURE_SALT_SIZE             8
#define SECURE_DATA_MAGIC            "WeeChat2"
#define SECURE_DATA_MAGIC_SIZE       8
#define SECURE_DATA_KDF_PARAMS_SIZE  12
#define SECURE_KDF_SALT_SIZE         16
#define SECURE_KDF_TIME_COST         2
#define SECURE_KDF_MEMORY_COST       19456
#define SECURE_KDF_PARALLELISM       1
#define SECURE_KDF_MAX_TIME_COST     8
#define SECURE_KDF_MAX_MEMORY_COST   (256 * 1024)
#define SECURE_KDF_MAX_PARALLELISM   16
#define SECURE_KDF_KEY_SIZE          (512 / 8)
#define SECURE_IV_HMAC_SIZE          (512 / 8)

struct t_secure_kdf_key
{
    char *passphrase;                  /* passphrase (NULL if no key)       */
    char salt[SECURE_KDF_SALT_SIZE];   /* salt                              */
    int time_cost;                     /* Argon2id: number of iterations    */
    int memory_cost;                   /* Argon2id: memory used (in KiB)    */
    int parallelism;                   /* Argon2id: number of lanes         */
    unsigned char key[SECURE_KDF_KEY_SIZE]; /* key derived with Argon2id    */
};

extern char *secure_passphrase;
extern struct t_hashtable *secure_hashtable_data;
extern struct t_hashtable *secure_hashtable_data_encrypted;
extern int secure_data_encrypted;
extern char *secure_decrypt_error[];

extern void secure_derive_key_free_last (void);
extern void secure_derive_key_free (void);
extern int secure_encrypt_data (const char *data, int length_data,
                                int hash_algo, int cipher,
                                const char *passphrase, char **encrypted,
                                int *length_encrypted);
extern int secure_decrypt_data (const char *buffer, int length_buffer,
                                int hash_algo, int cipher,
                                const char *passphrase, char **decrypted,
                                int *length_decrypted);
extern int secure_decrypt_data_not_decrypted (const char *passphrase);
extern int secure_init (void);
extern void secure_end (void);

#endif /* WEECHAT_SECURE_H */
