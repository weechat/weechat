/*
 * SPDX-FileCopyrightText: 2013-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#ifndef WEECHAT_SECURE_CONFIG_H
#define WEECHAT_SECURE_CONFIG_H

#define SECURE_CONFIG_NAME "sec"
#define SECURE_CONFIG_PRIO_NAME "120000|sec"

/*
 * Version 2: data encrypted with a key derived by Argon2id (file cannot be
 * read by older versions).
 */
#define SECURE_CONFIG_VERSION 2

/* Context to write data in sec.conf */
struct t_secure_config_data_write
{
    struct t_config_file *config_file; /* secured data config file         */
    int error;                         /* 1 if a data could not be written  */
    int count;                         /* number of data written            */
};

extern struct t_config_file *secure_config_file;

extern struct t_config_option *secure_config_crypt_cipher;
extern struct t_config_option *secure_config_crypt_hash_algo;
extern struct t_config_option *secure_config_crypt_passphrase_command;
extern struct t_config_option *secure_config_crypt_salt;

extern int secure_config_read (void);
extern int secure_config_write (void);
extern int secure_config_init (void);
extern void secure_config_free (void);

#endif /* WEECHAT_SECURE_CONFIG_H */
