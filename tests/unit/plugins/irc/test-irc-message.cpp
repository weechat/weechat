/*
 * SPDX-FileCopyrightText: 2019-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test IRC message functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

#include <string>

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include "string.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hashtable.h"
#include "src/core/core-hook.h"
#include "src/core/core-string.h"
#include "src/plugins/plugin.h"
#include "src/plugins/irc/irc-color.h"
#include "src/plugins/irc/irc-config.h"
#include "src/plugins/irc/irc-ignore.h"
#include "src/plugins/irc/irc-message.h"
#include "src/plugins/irc/irc-server.h"

extern int irc_message_split_string (struct t_irc_message_split_context *context,
                                     const char *tags, const char *host,
                                     const char *command, const char *target,
                                     const char *prefix, const char *arguments,
                                     const char *suffix, const char delimiter,
                                     int keep_delimiter,
                                     int max_length_nick_user_host,
                                     int max_length,
                                     enum t_irc_message_split_formatting formatting);
extern long irc_message_batch_bytes (const char *body, int concat);
extern struct t_hashtable *irc_message_split_batch_line (const char *host,
                                                         const char *command,
                                                         const char *target,
                                                         const char *line,
                                                         int max_length_nick_user_host,
                                                         int max_length,
                                                         int max_bytes,
                                                         struct t_irc_color_formatting *formatting,
                                                         int *messages);
extern char *irc_message_build_batch_tags (const char *batch_ref,
                                           const char *tags, int concat);
extern const char *irc_message_split_skip_codes (const char *string,
                                                 enum t_irc_message_split_formatting formatting);
extern void irc_message_split_scan (struct t_irc_message_split_scan *scan,
                                    const char *arguments,
                                    const char delimiter, int keep_delimiter,
                                    int max_length,
                                    enum t_irc_message_split_formatting formatting,
                                    struct t_irc_color_formatting *text_formatting);
extern int irc_message_split_get_msg_max_length (struct t_irc_server *server);
extern int irc_message_split_get_max_length_nick_user_host (struct t_irc_server *server);
extern void irc_message_new_batch (struct t_irc_message_split_context *context,
                                   const char *target, char *batch_ref,
                                   int batch_ref_size, char **multiline_args,
                                   int *index_multiline_args);
}

#define NICK_256_WITH_SPACE "nick_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx" \
    "xxxxxxxxxxxxxx_64_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx" \
    "xxxxxx_128_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx" \
    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx_256 test"

#define LOREM_IPSUM_512 "Lorem ipsum dolor sit amet, consectetur adipiscing " \
    "elit. Fusce auctor ac leo ut maximus. Curabitur vestibulum facilisis ne" \
    "que, vitae sodales elit pulvinar ac. Mauris suscipit pharetra metus eu " \
    "hendrerit. Proin viverra ligula ut nibh malesuada, vel vehicula leo pul" \
    "vinar. Nullam tellus dolor, posuere sed orci in, pretium fermentum ante" \
    ". Donec a quam vulputate, fermentum nisi nec, convallis sapien. Vestibu" \
    "lum malesuada dui eget iaculis sagittis. Praesent egestas non ex quis b" \
    "landit. Maecenas quis leo nunc. In."

#define LOREM_IPSUM_1024 "Lorem ipsum dolor sit amet, consectetur adipiscing" \
    " elit. Fusce auctor ac leo ut maximus. Curabitur vestibulum facilisis n" \
    "eque, vitae sodales elit pulvinar ac. Mauris suscipit pharetra metus eu" \
    " hendrerit. Proin viverra ligula ut nibh malesuada, vel vehicula leo pu" \
    "lvinar. Nullam tellus dolor, posuere sed orci in, pretium fermentum ant" \
    "e. Donec a quam vulputate, fermentum nisi nec, convallis sapien. Vestib" \
    "ulum malesuada dui eget iaculis sagittis. Praesent egestas non ex quis " \
    "blandit. Maecenas quis leo nunc. Integer eget tincidunt sapien, id lobo" \
    "rtis libero. Aliquam posuere turpis in libero luctus pharetra. Vestibul" \
    "um dui augue, volutpat ultricies laoreet in, varius sodales ante. Ut ne" \
    "c urna non lacus bibendum scelerisque. Nullam convallis aliquet lectus " \
    "interdum volutpat. Phasellus lacus tortor, elementum hendrerit lobortis" \
    " ac, commodo id augue. Morbi imperdiet interdum consequat. Mauris purus" \
    " lectus, ultrices sed velit et, pretium rhoncus erat. Pellentesque pell" \
    "entesque efficitur nisl quis sodales. Nam hendreri."

#define CHANNELS_512 "#channel01,#channel02,#channel03,#channel04,#channel05" \
    ",#channel06,#channel07,#channel08,#channel09,#channel10,#channel11,#cha" \
    "nnel12,#channel13,#channel14,#channel15,#channel16,#channel17,#channel1" \
    "8,#channel19,#channel20,#channel21,#channel22,#channel23,#channel24,#ch" \
    "annel25,#channel26,#channel27,#channel28,#channel29,#channel30,#channel" \
    "31,#channel32,#channel33,#channel34,#channel35,#channel36,#channel37,#c" \
    "hannel38,#channel39,#channel40,#channel41,#channel42,#channel43,#channe" \
    "l44,#channel45,#channel46,#cha47"

#define NICKS_512_SPACE "nick01 nick02 nick03 nick04 nick05 nick06 nick07 ni" \
    "ck08 nick09 nick10 nick11 nick12 nick13 nick14 nick15 nick16 nick17 nic" \
    "k18 nick19 nick20 nick21 nick22 nick23 nick24 nick25 nick26 nick27 nick" \
    "28 nick29 nick30 nick31 nick32 nick33 nick34 nick35 nick36 nick37 nick3" \
    "8 nick39 nick40 nick41 nick42 nick43 nick44 nick45 nick46 nick47 nick48" \
    " nick49 nick50 nick51 nick52 nick53 nick54 nick55 nick56 nick57 nick58 " \
    "nick59 nick60 nick61 nick62 nick63 nick64 nick65 nick66 nick67 nick68 n" \
    "ick69 nick70 nick71 nick72 nick__73"

#define NICKS_512_COMMA "nick01,nick02,nick03,nick04,nick05,nick06,nick07,ni" \
    "ck08,nick09,nick10,nick11,nick12,nick13,nick14,nick15,nick16,nick17,nic" \
    "k18,nick19,nick20,nick21,nick22,nick23,nick24,nick25,nick26,nick27,nick" \
    "28,nick29,nick30,nick31,nick32,nick33,nick34,nick35,nick36,nick37,nick3" \
    "8,nick39,nick40,nick41,nick42,nick43,nick44,nick45,nick46,nick47,nick48" \
    ",nick49,nick50,nick51,nick52,nick53,nick54,nick55,nick56,nick57,nick58," \
    "nick59,nick60,nick61,nick62,nick63,nick64,nick65,nick66,nick67,nick68,n" \
    "ick69,nick70,nick71,nick72,nick__73"

#define MSG_005 "CHANTYPES=# EXCEPTS INVEX "                                  \
    "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 PREFIX=(ov)@+ "   \
    "MAXLIST=bqeI:100 MODES=4 NETWORK=libera STATUSMSG=@+ CALLERID=g "        \
    "CASEMAPPING=rfc1459 CHARSET=ascii NICKLEN=16 CHANNELLEN=50 "             \
    "TOPICLEN=390 DEAF=D FNC TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,"          \
    "PRIVMSG:4,NOTICE:4,ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 "       \
    "SAFELIST ELIST=CTU CPRIVMSG :are supported by this server"

#define MSG_LONG_005 "CHANTYPES=# EXCEPTS INVEX "                             \
    "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 PREFIX=(ov)@+ "   \
    "MAXLIST=bqeI:100 MODES=4 NETWORK=libera STATUSMSG=@+ CALLERID=g "        \
    "CASEMAPPING=rfc1459 CHARSET=ascii NICKLEN=16 CHANNELLEN=50 "             \
    "TOPICLEN=390 DEAF=D FNC TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,"          \
    "PRIVMSG:4,NOTICE:4,ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 "       \
    "SAFELIST ELIST=CTU CPRIVMSG TEST1:abc TEST2:dev TEST3:ghi TEST4:jkl "    \
    "TEST5:mno TEST6:pqr TEST7:stu TEST8:vwx TEST9:yz ABC:1 DEF:2 GHI:3 "     \
    "JKL:4 MNO:5 PQR:6 STU:7 VWX:8 YT:9 :are supported by this server"

#define STRING_200 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD" \
    "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVW" \
    "XYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP" \
    "QR"

#define STRING_400 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD" \
    "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVW" \
    "XYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP" \
    "QRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI" \
    "JKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB" \
    "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ"

#define STRING_1000 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABC" \
    "DEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUV" \
    "WXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO" \
    "PQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH" \
    "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA" \
    "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST" \
    "UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLM" \
    "NOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF" \
    "GHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXY" \
    "ZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQR" \
    "STUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJK" \
    "LMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD" \
    "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVW" \
    "XYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP" \
    "QRSTUVWXYZABCDEFGHIJKL"

#define STRING_1200 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABC" \
    "DEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUV" \
    "WXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO" \
    "PQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH" \
    "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA" \
    "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST" \
    "UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLM" \
    "NOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF" \
    "GHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXY" \
    "ZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQR" \
    "STUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJK" \
    "LMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD" \
    "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVW" \
    "XYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP" \
    "QRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI" \
    "JKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB" \
    "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTU" \
    "VWXYZABCD"

#define WEE_CHECK_PARSE(__tags, __message_without_tags, __nick, __user, \
                        __host, __command, __channel, __arguments,      \
                        __text, __params, __num_params,                 \
                        __pos_command, __pos_arguments,                 \
                        __pos_channel, __pos_text, __server, __message) \
    tags = NULL;                                                        \
    message_without_tags = NULL;                                        \
    nick = NULL;                                                        \
    user = NULL;                                                        \
    host = NULL;                                                        \
    command = NULL;                                                     \
    channel = NULL;                                                     \
    arguments = NULL;                                                   \
    text = NULL;                                                        \
    params = NULL;                                                      \
    num_params = -1;                                                    \
    pos_command = -1;                                                   \
    pos_channel = -1;                                                   \
    pos_text = -1;                                                      \
                                                                        \
    irc_message_parse (__server, __message, &tags,                      \
                       &message_without_tags,                           \
                       &nick, &user, &host, &command, &channel,         \
                       &arguments, &text, &params, &num_params,         \
                       &pos_command, &pos_arguments,                    \
                       &pos_channel, &pos_text);                        \
                                                                        \
    STRCMP_EQUAL(__tags, tags);                                         \
    STRCMP_EQUAL(__message_without_tags, message_without_tags);         \
    STRCMP_EQUAL(__nick, nick);                                         \
    STRCMP_EQUAL(__user, user);                                         \
    STRCMP_EQUAL(__host, host);                                         \
    STRCMP_EQUAL(__command, command);                                   \
    STRCMP_EQUAL(__channel, channel);                                   \
    STRCMP_EQUAL(__arguments, arguments);                               \
    STRCMP_EQUAL(__text, text);                                         \
    if (__params == NULL)                                               \
    {                                                                   \
        POINTERS_EQUAL(NULL, params);                                   \
    }                                                                   \
    else                                                                \
    {                                                                   \
        ptr_params = __params;                                          \
        for (i = 0; ptr_params[i]; i++)                                 \
        {                                                               \
            if (!params[i])                                             \
            {                                                           \
                snprintf (str_error, sizeof (str_error),                \
                          "params[%d] should not be NULL",              \
                          i);                                           \
                FAIL(str_error);                                        \
            }                                                           \
            else                                                        \
            {                                                           \
                STRCMP_EQUAL(ptr_params[i], params[i]);                 \
            }                                                           \
        }                                                               \
        STRCMP_EQUAL(NULL, params[i]);                                  \
    }                                                                   \
    LONGS_EQUAL(__pos_command, pos_command);                            \
    LONGS_EQUAL(__pos_arguments, pos_arguments);                        \
    LONGS_EQUAL(__pos_channel, pos_channel);                            \
    LONGS_EQUAL(__pos_text, pos_text);                                  \
                                                                        \
    if (tags)                                                           \
        free (tags);                                                    \
    if (message_without_tags)                                           \
        free (message_without_tags);                                    \
    if (nick)                                                           \
        free (nick);                                                    \
    if (host)                                                           \
        free (host);                                                    \
    if (command)                                                        \
        free (command);                                                 \
    if (channel)                                                        \
        free (channel);                                                 \
    if (arguments)                                                      \
        free (arguments);                                               \
    if (text)                                                           \
        free (text);

TEST_GROUP(IrcMessage)
{
};

/*
 * Test functions:
 *   irc_message_parse_params
 */

TEST(IrcMessage, ParseParams)
{
    char **params;
    int num_params;

    irc_message_parse_params (NULL, NULL, NULL);
    irc_message_parse_params ("", NULL, NULL);

    params = (char **)0x1;
    num_params = -1;
    irc_message_parse_params (NULL, &params, &num_params);
    LONGS_EQUAL(0, num_params);
    POINTERS_EQUAL(NULL, params);

    /* Empty string */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("", &params, &num_params);
    LONGS_EQUAL(1, num_params);
    CHECK(params);
    STRCMP_EQUAL("", params[0]);
    STRCMP_EQUAL(NULL, params[1]);
    string_free_split (params);

    /* Empty trailing parameter */
    params = NULL;
    num_params = -1;
    irc_message_parse_params (":", &params, &num_params);
    LONGS_EQUAL(1, num_params);
    CHECK(params);
    STRCMP_EQUAL("", params[0]);
    STRCMP_EQUAL(NULL, params[1]);
    string_free_split (params);

    /* Single parameter */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1", &params, &num_params);
    LONGS_EQUAL(1, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL(NULL, params[1]);
    string_free_split (params);

    /* Single parameter with trailing space */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 ", &params, &num_params);
    LONGS_EQUAL(1, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL(NULL, params[1]);
    string_free_split (params);

    /* Two parameters */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 param2", &params, &num_params);
    LONGS_EQUAL(2, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("param2", params[1]);
    STRCMP_EQUAL(NULL, params[2]);
    string_free_split (params);

    /* Trailing spaces */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 param2  ", &params, &num_params);
    LONGS_EQUAL(2, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("param2", params[1]);
    STRCMP_EQUAL(NULL, params[2]);
    string_free_split (params);

    /* Leading and trailing spaces */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("  param1 param2  ", &params, &num_params);
    LONGS_EQUAL(2, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("param2", params[1]);
    STRCMP_EQUAL(NULL, params[2]);
    string_free_split (params);

    /* Empty trailing parameter */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 :", &params, &num_params);
    LONGS_EQUAL(2, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("", params[1]);
    STRCMP_EQUAL(NULL, params[2]);
    string_free_split (params);

    /* Trailing parameter */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 :trailing  params ", &params, &num_params);
    LONGS_EQUAL(2, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("trailing  params ", params[1]);
    STRCMP_EQUAL(NULL, params[2]);
    string_free_split (params);

    /* Trailing parameter with colon inside */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 param2 param3  :trailing  params :here ",
                              &params, &num_params);
    LONGS_EQUAL(4, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("param2", params[1]);
    STRCMP_EQUAL("param3", params[2]);
    STRCMP_EQUAL("trailing  params :here ", params[3]);
    STRCMP_EQUAL(NULL, params[4]);
    string_free_split (params);

    /* With params set to NULL */
    params = (char **)0x1;
    num_params = -1;
    irc_message_parse_params ("param1 param2 param3  :trailing  params :here ",
                              NULL, &num_params);
    LONGS_EQUAL(4, num_params);
    POINTERS_EQUAL(0x1, params);

    /* With num_params set to NULL */
    params = NULL;
    num_params = -1;
    irc_message_parse_params ("param1 param2 param3  :trailing  params :here ",
                              &params, NULL);
    LONGS_EQUAL(-1, num_params);
    CHECK(params);
    STRCMP_EQUAL("param1", params[0]);
    STRCMP_EQUAL("param2", params[1]);
    STRCMP_EQUAL("param3", params[2]);
    STRCMP_EQUAL("trailing  params :here ", params[3]);
    STRCMP_EQUAL(NULL, params[4]);
    string_free_split (params);
}

/*
 * Test functions:
 *   irc_message_parse
 */

TEST(IrcMessage, Parse)
{
    char *tags, *message_without_tags, *nick, *user, *host, *command, *channel;
    char *arguments, *text, **params, str_error[4096];
    const char **ptr_params;
    const char *params_away[] = { "I am away", NULL };
    const char *params_caps[] = {
        "*", "LS", "identify-msg multi-prefix sasl", NULL
    };
    const char *params_join[] = { "#channel", NULL };
    const char *params_join_extended[] = {
        "#channel", "account", "real name", NULL
    };
    const char *params_kick[] = { "#channel", "nick2", "kick reason", NULL };
    const char *params_mode[] = { "#channel", "+o", "nick", NULL };
    const char *params_mode_colon[] = { "#channel", "+o nick", NULL };
    const char *params_nick[] = { "newnick", NULL };
    const char *params_notice[] = {
        "AUTH", "*** Looking up your hostname...", NULL
    };
    const char *params_ping[] = { "arguments", NULL };
    const char *params_part[] = { "#channel", NULL };
    const char *params_invite[] = { "nick2", "#channel", NULL };
    const char *params_privmsg_no_msg[] = { "#channel", NULL };
    const char *params_privmsg_empty_msg[] = { "#channel", "", NULL };
    const char *params_privmsg[] = { "#channel", "the message", NULL };
    const char *params_privmsg_nick2[] = { "nick2", "the message", NULL };
    const char *params_005[] = {
        "mynick", "MODES=4", "CHANLIMIT=#:20", "NICKLEN=16", "USERLEN=10",
        "HOSTLEN=63", "TOPICLEN=450", "KICKLEN=450", "CHANNELLEN=30",
        "KEYLEN=23", "CHANTYPES=#", "PREFIX=(ov)@+", "CASEMAPPING=ascii",
        "CAPAB", "IRCD=dancer", "are available on this server", NULL
    };
    const char *params_301[] = {
        "mynick", "nick", "away message for nick", NULL
    };
    const char *params_error[] = {
        "nick", "#channel", "Cannot send to channel", NULL
    };
    int i, num_params, pos_command, pos_arguments, pos_channel, pos_text;

    WEE_CHECK_PARSE(NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                    NULL, -1,
                    -1, -1, -1, -1,
                    NULL, NULL);

    WEE_CHECK_PARSE(NULL, "", NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                    NULL, -1,
                    -1, -1, -1, -1,
                    NULL, "");

    WEE_CHECK_PARSE(NULL, ":nick!user@host", "nick", "user", "nick!user@host",
                    NULL, NULL, NULL, NULL,
                    NULL, -1,
                    -1, -1, -1, -1,
                    NULL, ":nick!user@host");

    /* AWAY */
    WEE_CHECK_PARSE(NULL, ":nick!user@host AWAY", "nick", "user",
                    "nick!user@host",
                    "AWAY", NULL, NULL, NULL,
                    NULL, -1,
                    16, -1, -1, -1,
                    NULL, ":nick!user@host AWAY");
    WEE_CHECK_PARSE(NULL, ":nick!user@host AWAY :I am away", "nick", "user",
                    "nick!user@host", "AWAY", NULL, ":I am away", "I am away",
                    params_away, 1,
                    16, 21, -1, 22,
                    NULL, ":nick!user@host AWAY :I am away");

    /* CAP */
    WEE_CHECK_PARSE(NULL,
                    ":irc.example.com CAP * LS :identify-msg multi-prefix sasl",
                    "irc.example.com", NULL, "irc.example.com", "CAP", "*",
                    "* LS :identify-msg multi-prefix sasl",
                    "LS :identify-msg multi-prefix sasl",
                    params_caps, 3,
                    17, 21, 21, 23,
                    NULL,
                    ":irc.example.com CAP * LS :identify-msg multi-prefix sasl");

    /* JOIN */
    WEE_CHECK_PARSE(NULL, ":nick!user@host JOIN #channel", "nick", "user",
                    "nick!user@host", "JOIN", "#channel", "#channel", NULL,
                    params_join, 1,
                    16, 21, 21, -1,
                    NULL, ":nick!user@host JOIN #channel");

    /* JOIN with colon */
    WEE_CHECK_PARSE(NULL, ":nick!user@host JOIN :#channel", "nick", "user",
                    "nick!user@host", "JOIN", "#channel", ":#channel", NULL,
                    params_join, 1,
                    16, 21, 22, -1,
                    NULL, ":nick!user@host JOIN :#channel");

    /* JOIN with extended join capability */
    WEE_CHECK_PARSE(NULL, ":nick!user@host JOIN #channel account :real name",
                    "nick", "user", "nick!user@host", "JOIN", "#channel",
                    "#channel account :real name", "account :real name",
                    params_join_extended, 3,
                    16, 21, 21, 30,
                    NULL, ":nick!user@host JOIN #channel account :real name");

    /* KICK */
    WEE_CHECK_PARSE(NULL, ":nick1!user@host KICK #channel nick2 :kick reason",
                    "nick1", "user", "nick1!user@host", "KICK", "#channel",
                    "#channel nick2 :kick reason", "nick2 :kick reason",
                    params_kick, 3,
                    17, 22, 22, 31,
                    NULL, ":nick1!user@host KICK #channel nick2 :kick reason");

    /* MODE */
    WEE_CHECK_PARSE(NULL, ":nick!user@host MODE #channel +o nick",
                    "nick", "user", "nick!user@host", "MODE", "#channel",
                    "#channel +o nick", "+o nick",
                    params_mode, 3,
                    16, 21, 21, 30,
                    NULL, ":nick!user@host MODE #channel +o nick");

    /* MODE with colon */
    WEE_CHECK_PARSE(NULL, ":nick!user@host MODE #channel :+o nick",
                    "nick", "user", "nick!user@host", "MODE", "#channel",
                    "#channel :+o nick", "+o nick",
                    params_mode_colon, 2,
                    16, 21, 21, 31,
                    NULL, ":nick!user@host MODE #channel :+o nick");

    /* NICK */
    WEE_CHECK_PARSE(NULL, ":oldnick!user@host NICK :newnick",
                    "oldnick", "user", "oldnick!user@host", "NICK", NULL,
                    ":newnick", "newnick",
                    params_nick, 1,
                    19, 24, -1, 25,
                    NULL, ":oldnick!user@host NICK :newnick");

    /* NOTICE */
    WEE_CHECK_PARSE(NULL, "NOTICE AUTH :*** Looking up your hostname...",
                    "AUTH", NULL, NULL, "NOTICE", "AUTH",
                    "AUTH :*** Looking up your hostname...",
                    "*** Looking up your hostname...",
                    params_notice, 2,
                    0, 7, 7, 13,
                    NULL, "NOTICE AUTH :*** Looking up your hostname...");

    /* PING */
    WEE_CHECK_PARSE(NULL, "PING :arguments", NULL, NULL, NULL, "PING", NULL,
                    ":arguments", "arguments",
                    params_ping, 1,
                    0, 5, -1, 6,
                    NULL, "PING :arguments");

    /* PART */
    WEE_CHECK_PARSE(NULL, ":nick!user@host PART #channel", "nick", "user",
                    "nick!user@host", "PART", "#channel", "#channel", NULL,
                    params_part, 1,
                    16, 21, 21, -1,
                    NULL, ":nick!user@host PART #channel");

    /* PART with colon */
    WEE_CHECK_PARSE(NULL, ":nick!user@host PART :#channel", "nick", "user",
                    "nick!user@host", "PART", "#channel", ":#channel", NULL,
                    params_part, 1,
                    16, 21, 22, -1,
                    NULL, ":nick!user@host PART :#channel");

    /* INVITE */
    WEE_CHECK_PARSE(NULL, ":nick!user@host INVITE nick2 #channel", "nick",
                    "user", "nick!user@host", "INVITE", "#channel",
                    "nick2 #channel",
                    NULL,
                    params_invite, 2,
                    16, 23, 29, -1,
                    NULL, ":nick!user@host INVITE nick2 #channel");

    /* PRIVMSG */
    WEE_CHECK_PARSE(NULL, ":nick PRIVMSG", "nick", NULL, "nick",
                    "PRIVMSG", NULL, NULL, NULL,
                    NULL, -1,
                    6, -1, -1, -1,
                    NULL, ":nick PRIVMSG");
    WEE_CHECK_PARSE(NULL, ":nick@host PRIVMSG", "nick", NULL, "nick@host",
                    "PRIVMSG", NULL, NULL, NULL,
                    NULL, -1,
                    11, -1, -1, -1,
                    NULL, ":nick@host PRIVMSG");
    WEE_CHECK_PARSE(NULL, ":nick!user@host PRIVMSG", "nick", "user",
                    "nick!user@host",
                    "PRIVMSG", NULL, NULL, NULL,
                    NULL, -1,
                    16, -1, -1, -1,
                    NULL, ":nick!user@host PRIVMSG");
    WEE_CHECK_PARSE(NULL, ":nick!user@host PRIVMSG #channel", "nick", "user",
                    "nick!user@host", "PRIVMSG", "#channel", "#channel", NULL,
                    params_privmsg_no_msg, 1,
                    16, 24, 24, -1,
                    NULL, ":nick!user@host PRIVMSG #channel");
    WEE_CHECK_PARSE(NULL, ":nick!user@host PRIVMSG #channel :", "nick", "user",
                    "nick!user@host", "PRIVMSG", "#channel", "#channel :", "",
                    params_privmsg_empty_msg, 1,
                    16, 24, 24, 34,
                    NULL, ":nick!user@host PRIVMSG #channel :");
    WEE_CHECK_PARSE(NULL, ":nick!user@host PRIVMSG #channel :the message",
                    "nick", "user", "nick!user@host", "PRIVMSG", "#channel",
                    "#channel :the message", "the message",
                    params_privmsg, 2,
                    16, 24, 24, 34,
                    NULL, ":nick!user@host PRIVMSG #channel :the message");

    /* PRIVMSG with tags */
    WEE_CHECK_PARSE("time=2019-08-03T12:13:00.000Z",
                    ":nick!user@host PRIVMSG #channel :the message",
                    "nick", "user", "nick!user@host", "PRIVMSG", "#channel",
                    "#channel :the message", "the message",
                    params_privmsg, 2,
                    47, 55, 55, 65,
                    NULL,
                    "@time=2019-08-03T12:13:00.000Z :nick!user@host PRIVMSG "
                    "#channel :the message");

    /* PRIVMSG with tags and extra spaces*/
    WEE_CHECK_PARSE("time=2019-08-03T12:13:00.000Z",
                    ":nick!user@host  PRIVMSG  #channel  :the message",
                    "nick", "user", "nick!user@host", "PRIVMSG", "#channel",
                    "#channel  :the message", "the message",
                    params_privmsg, 2,
                    49, 58, 58, 69,
                    NULL,
                    "@time=2019-08-03T12:13:00.000Z  :nick!user@host  "
                    "PRIVMSG  #channel  :the message");

    /* PRIVMSG to a nick */
    WEE_CHECK_PARSE(NULL, ":nick!user@host PRIVMSG nick2 :the message",
                    "nick", "user", "nick!user@host", "PRIVMSG", "nick2",
                    "nick2 :the message", "the message",
                    params_privmsg_nick2, 2,
                    16, 24, 24, 31,
                    NULL, ":nick!user@host PRIVMSG nick2 :the message");

    /* 005 */
    WEE_CHECK_PARSE(NULL,
                    ":irc.example.com 005 mynick MODES=4 CHANLIMIT=#:20 "
                    "NICKLEN=16 USERLEN=10 HOSTLEN=63 TOPICLEN=450 "
                    "KICKLEN=450 CHANNELLEN=30 KEYLEN=23 CHANTYPES=# "
                    "PREFIX=(ov)@+ CASEMAPPING=ascii CAPAB IRCD=dancer "
                    ":are available on this server",
                    "irc.example.com", NULL, "irc.example.com", "005",
                    "mynick",
                    "mynick MODES=4 CHANLIMIT=#:20 NICKLEN=16 USERLEN=10 "
                    "HOSTLEN=63 TOPICLEN=450 KICKLEN=450 CHANNELLEN=30 "
                    "KEYLEN=23 CHANTYPES=# PREFIX=(ov)@+ CASEMAPPING=ascii "
                    "CAPAB IRCD=dancer :are available on this server",
                    "MODES=4 CHANLIMIT=#:20 NICKLEN=16 USERLEN=10 HOSTLEN=63 "
                    "TOPICLEN=450 KICKLEN=450 CHANNELLEN=30 KEYLEN=23 "
                    "CHANTYPES=# PREFIX=(ov)@+ CASEMAPPING=ascii CAPAB "
                    "IRCD=dancer :are available on this server",
                    params_005, 16,
                    17, 21, 21, 28,
                    NULL,
                    ":irc.example.com 005 mynick MODES=4 CHANLIMIT=#:20 "
                    "NICKLEN=16 USERLEN=10 HOSTLEN=63 TOPICLEN=450 "
                    "KICKLEN=450 CHANNELLEN=30 KEYLEN=23 CHANTYPES=# "
                    "PREFIX=(ov)@+ CASEMAPPING=ascii CAPAB IRCD=dancer "
                    ":are available on this server");

    /* 301 */
    WEE_CHECK_PARSE(NULL,
                    ":irc.example.com 301 mynick nick :away message for nick",
                    "irc.example.com", NULL, "irc.example.com", "301",
                    "mynick",
                    "mynick nick :away message for nick",
                    "nick :away message for nick",
                    params_301, 3,
                    17, 21, 21, 28,
                    NULL,
                    ":irc.example.com 301 mynick nick :away message for nick");

    /* Error */
    WEE_CHECK_PARSE(NULL,
                    "404 nick #channel :Cannot send to channel",
                    "nick", NULL, NULL, "404", "#channel",
                    "nick #channel :Cannot send to channel",
                    "Cannot send to channel",
                    params_error, 3,
                    0, 4, 9, 19,
                    NULL,
                    "404 nick #channel :Cannot send to channel");
    WEE_CHECK_PARSE(NULL,
                    ":irc.example.com 404 nick #channel :Cannot send to channel",
                    "irc.example.com", NULL, "irc.example.com", "404",
                    "#channel",
                    "nick #channel :Cannot send to channel",
                    "Cannot send to channel",
                    params_error, 3,
                    17, 21, 26, 36,
                    NULL,
                    ":irc.example.com 404 nick #channel :Cannot send to channel");
}

/*
 * Test functions:
 *   irc_message_parse_to_hashtable
 */

TEST(IrcMessage, ParseToHashtable)
{
    struct t_hashtable *hashtable;

    hashtable = irc_message_parse_to_hashtable (NULL, "PING :arguments here");
    CHECK(hashtable);
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "tags"));
    STRCMP_EQUAL(NULL,
                 (const char *)hashtable_get (hashtable, "tag_time"));
    STRCMP_EQUAL(NULL,
                 (const char *)hashtable_get (hashtable, "tag_tag2"));
    STRCMP_EQUAL("PING :arguments here",
                 (const char *)hashtable_get (hashtable, "message_without_tags"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "nick"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "host"));
    STRCMP_EQUAL("PING",
                 (const char *)hashtable_get (hashtable, "command"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "channel"));
    STRCMP_EQUAL(":arguments here",
                 (const char *)hashtable_get (hashtable, "arguments"));
    STRCMP_EQUAL("arguments here",
                 (const char *)hashtable_get (hashtable, "text"));
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "num_params"));
    STRCMP_EQUAL("arguments here",
                 (const char *)hashtable_get (hashtable, "param1"));
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (hashtable, "pos_command"));
    STRCMP_EQUAL("5",
                 (const char *)hashtable_get (hashtable, "pos_arguments"));
    STRCMP_EQUAL("-1",
                 (const char *)hashtable_get (hashtable, "pos_channel"));
    STRCMP_EQUAL("6",
                 (const char *)hashtable_get (hashtable, "pos_text"));
    hashtable_free (hashtable);

    hashtable = irc_message_parse_to_hashtable (
        NULL,
        "@time=2019-08-03T12:13:00.000Z;tag2=value\\sspace "
        ":nick!user@host PRIVMSG #channel :the message");
    CHECK(hashtable);
    STRCMP_EQUAL("time=2019-08-03T12:13:00.000Z;tag2=value\\sspace",
                 (const char *)hashtable_get (hashtable, "tags"));
    STRCMP_EQUAL("2019-08-03T12:13:00.000Z",
                 (const char *)hashtable_get (hashtable, "tag_time"));
    STRCMP_EQUAL("value space",
                 (const char *)hashtable_get (hashtable, "tag_tag2"));
    STRCMP_EQUAL(":nick!user@host PRIVMSG #channel :the message",
                 (const char *)hashtable_get (hashtable, "message_without_tags"));
    STRCMP_EQUAL("nick",
                 (const char *)hashtable_get (hashtable, "nick"));
    STRCMP_EQUAL("nick!user@host",
                 (const char *)hashtable_get (hashtable, "host"));
    STRCMP_EQUAL("PRIVMSG",
                 (const char *)hashtable_get (hashtable, "command"));
    STRCMP_EQUAL("#channel",
                 (const char *)hashtable_get (hashtable, "channel"));
    STRCMP_EQUAL("#channel :the message",
                 (const char *)hashtable_get (hashtable, "arguments"));
    STRCMP_EQUAL("the message",
                 (const char *)hashtable_get (hashtable, "text"));
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "num_params"));
    STRCMP_EQUAL("#channel",
                 (const char *)hashtable_get (hashtable, "param1"));
    STRCMP_EQUAL("the message",
                 (const char *)hashtable_get (hashtable, "param2"));
    STRCMP_EQUAL("65",
                 (const char *)hashtable_get (hashtable, "pos_command"));
    STRCMP_EQUAL("73",
                 (const char *)hashtable_get (hashtable, "pos_arguments"));
    STRCMP_EQUAL("73",
                 (const char *)hashtable_get (hashtable, "pos_channel"));
    STRCMP_EQUAL("83",
                 (const char *)hashtable_get (hashtable, "pos_text"));
    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   irc_message_parse_cap_value
 */

TEST(IrcMessage, ParseCapValue)
{
    struct t_hashtable *hashtable;

    POINTERS_EQUAL(NULL, irc_message_parse_cap_value (NULL));

    hashtable = irc_message_parse_cap_value ("");
    CHECK(hashtable);
    LONGS_EQUAL(0, hashtable->items_count);
    hashtable_free (hashtable);

    hashtable = irc_message_parse_cap_value ("key1=value1,key2,key3=123");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("value1", (const char *)hashtable_get (hashtable, "key1"));
    STRCMP_EQUAL(NULL, (const char *)hashtable_get (hashtable, "key2"));
    STRCMP_EQUAL("123", (const char *)hashtable_get (hashtable, "key3"));
    hashtable_free (hashtable);
}

/*
 * Test functions:
 *   irc_message_parse_cap_multiline_value
 */

TEST(IrcMessage, ParseCapMultilineValue)
{
    struct t_irc_server *server;

    server = irc_server_alloc ("test_multiline");
    CHECK(server);

    irc_message_parse_cap_multiline_value (NULL, NULL);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, NULL);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-bytes=2048");
    LONGS_EQUAL(2048, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-lines=8");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(8, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-bytes=2048,max-lines=8");
    LONGS_EQUAL(2048, server->multiline_max_bytes);
    LONGS_EQUAL(8, server->multiline_max_lines);

    /* Invalid values: default values are used */
    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-bytes=0,max-lines=-1");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-bytes=-5,max-lines=0");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    server->multiline_max_bytes = 0;
    server->multiline_max_lines = 0;
    irc_message_parse_cap_multiline_value (server, "max-bytes=abc,max-lines=10x");
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, server->multiline_max_bytes);
    LONGS_EQUAL(IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES, server->multiline_max_lines);

    irc_server_free (server);
}

char *
convert_irc_charset_cb (const void *pointer, void *data,
                        const char *modifier, const char *modifier_data,
                        const char *string)
{
    char *new_string;
    int length;

    /* Make C++ compiler happy. */
    (void) pointer;
    (void) data;
    (void) modifier;
    (void) modifier_data;

    if (!string)
        return NULL;

    length = strlen (string) + 32 + 1;
    new_string = (char *)malloc (length);
    if (!new_string)
        return NULL;

    snprintf (new_string, length, "%s MODIFIED", string);

    return new_string;
}

/*
 * Test functions:
 *   irc_message_is_empty
 */

TEST(IrcMessage, IsEmpty)
{
    LONGS_EQUAL(1, irc_message_is_empty (NULL));
    LONGS_EQUAL(1, irc_message_is_empty (""));
    LONGS_EQUAL(1, irc_message_is_empty ("\n"));
    LONGS_EQUAL(1, irc_message_is_empty ("\n\n\n\n\n\n\n\n"));

    LONGS_EQUAL(0, irc_message_is_empty (" "));
    LONGS_EQUAL(0, irc_message_is_empty ("\n "));
    LONGS_EQUAL(0, irc_message_is_empty ("\n \n"));
    LONGS_EQUAL(0, irc_message_is_empty ("test"));
}

/*
 * Test functions:
 *   irc_message_convert_charset
 */

TEST(IrcMessage, ConvertCharset)
{
    struct t_hook *hook;
    char *str;

    hook = hook_modifier (NULL, "convert_irc_charset",
                          &convert_irc_charset_cb, NULL, NULL);

    STRCMP_EQUAL(NULL,
                 irc_message_convert_charset (NULL, 0,
                                              "convert_irc_charset", NULL));

    str = irc_message_convert_charset ("PRIVMSG #channel :this is a test", 18,
                                       "convert_irc_charset", NULL);
    STRCMP_EQUAL("PRIVMSG #channel :this is a test MODIFIED", str);
    free (str);

    unhook (hook);
}

/*
 * Test functions:
 *   irc_message_get_nick_from_host
 */

TEST(IrcMessage, GetNickFromHost)
{
    STRCMP_EQUAL(NULL, irc_message_get_nick_from_host (NULL));
    STRCMP_EQUAL("", irc_message_get_nick_from_host (""));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host ("nick"));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host ("nick "));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host ("nick test"));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host (":nick "));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host (":nick!host"));
    STRCMP_EQUAL("nick", irc_message_get_nick_from_host (":nick!user@host"));
    STRCMP_EQUAL("nick_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                 "x_64_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"
                 "xxxx_12",
                 irc_message_get_nick_from_host (NICK_256_WITH_SPACE));
}

/*
 * Test functions:
 *   irc_message_get_address_from_host
 */

TEST(IrcMessage, GetAddressFromHost)
{
    STRCMP_EQUAL(NULL, irc_message_get_address_from_host (NULL));
    STRCMP_EQUAL("", irc_message_get_address_from_host (""));
    STRCMP_EQUAL("", irc_message_get_address_from_host ("host"));
    STRCMP_EQUAL("", irc_message_get_address_from_host ("host "));
    STRCMP_EQUAL("", irc_message_get_address_from_host ("host test"));
    STRCMP_EQUAL("", irc_message_get_address_from_host (":host "));
    STRCMP_EQUAL("host", irc_message_get_address_from_host (":nick!host"));
    STRCMP_EQUAL("user@host",
                 irc_message_get_address_from_host (":nick!user@host"));
}

/*
 * Test functions:
 *   irc_message_ignored
 */

TEST(IrcMessage, Ignored)
{
    struct t_irc_server *server;
    struct t_irc_ignore *ignore1, *ignore2;

    server = irc_server_alloc ("test_ignore");
    CHECK(server);

    ignore1 = irc_ignore_new ("^alice@host1$", "test_ignore", "#test1");
    ignore2 = irc_ignore_new ("^bob@host2$", "test_ignore", "#test2");

    LONGS_EQUAL(0, irc_message_ignored (NULL, NULL));
    LONGS_EQUAL(0, irc_message_ignored (NULL, ""));
    LONGS_EQUAL(0, irc_message_ignored (NULL,
                                        ":alice@host1 PRIVMSG #test1 :hi!"));

    LONGS_EQUAL(1, irc_message_ignored (server,
                                        ":alice@host1 PRIVMSG #test1 :hi!"));
    LONGS_EQUAL(0, irc_message_ignored (server,
                                        ":alice@host1 PRIVMSG #test :hi!"));
    LONGS_EQUAL(0, irc_message_ignored (server,
                                        ":alice@host2 PRIVMSG #test1 :hi!"));

    LONGS_EQUAL(1, irc_message_ignored (server,
                                        ":bob@host2 PRIVMSG #test2 :hi!"));
    LONGS_EQUAL(0, irc_message_ignored (server,
                                        ":bob@host2 PRIVMSG #test :hi!"));
    LONGS_EQUAL(0, irc_message_ignored (server,
                                        ":bob2@host2 PRIVMSG #test2 :hi!"));

    irc_ignore_free (ignore1);
    irc_ignore_free (ignore2);
    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_message_replace_vars
 */

TEST(IrcMessage, ReplaceVars)
{
    struct t_irc_server *server;
    char *str;

    server = irc_server_alloc ("my_ircd");
    CHECK(server);

    WEE_TEST_STR(NULL, irc_message_replace_vars (NULL, NULL, NULL, 0));
    WEE_TEST_STR(NULL, irc_message_replace_vars (server, NULL, NULL, 0));
    WEE_TEST_STR(NULL, irc_message_replace_vars (NULL, "#test", NULL, 0));
    WEE_TEST_STR(NULL, irc_message_replace_vars (server, "#test", NULL, 0));
    WEE_TEST_STR("", irc_message_replace_vars (NULL, NULL, "", 0));
    WEE_TEST_STR("", irc_message_replace_vars (server, NULL, "", 0));
    WEE_TEST_STR("", irc_message_replace_vars (NULL, "#test", "", 0));
    WEE_TEST_STR("", irc_message_replace_vars (server, "#test", "", 0));

    /* Empty nick, empty channel, empty server */
    WEE_TEST_STR("nick '', channel '', server ''",
                 irc_message_replace_vars (
                     NULL, NULL,
                     "nick '$nick', channel '$channel', server '$server'", 0));

    irc_server_set_nick (server, "my_nick");

    /* Nick, empty channel, server */
    WEE_TEST_STR("nick 'my_nick', channel '', server 'my_ircd'",
                 irc_message_replace_vars (
                     server, NULL,
                     "nick '$nick', channel '$channel', server '$server'", 0));

    /* Nick, channel, server */
    WEE_TEST_STR("nick 'my_nick', channel '#test', server 'my_ircd'",
                 irc_message_replace_vars (
                     server, "#test",
                     "nick '$nick', channel '$channel', server '$server'", 0));

    /* Nick, channel, server (2 vars for each) */
    WEE_TEST_STR("nick 'my_nick', channel '#test', server 'my_ircd', "
                 "nick 'my_nick', channel '#test', server 'my_ircd'",
                 irc_message_replace_vars (
                     server, "#test",
                     "nick '$nick', channel '$channel', server '$server', "
                     "nick '$nick', channel '$channel', server '$server'", 0));

    /* No escape of "${" in values of vars */
    WEE_TEST_STR("channel '#${x}'",
                 irc_message_replace_vars (
                     server, "#${x}", "channel '$channel'", 0));

    /* Escape "${" in values of vars (they must not be evaluated) */
    WEE_TEST_STR("channel '#\\${x}', ${raw:${y}}",
                 irc_message_replace_vars (
                     server, "#${x}", "channel '$channel', ${raw:${y}}", 1));
    irc_server_set_nick (server, "${n}");
    WEE_TEST_STR("nick '\\${n}', channel '#a\\${b}\\${c}', server 'my_ircd'",
                 irc_message_replace_vars (
                     server, "#a${b}${c}",
                     "nick '$nick', channel '$channel', server '$server'", 1));
    WEE_TEST_STR("nick '', channel '', server ''",
                 irc_message_replace_vars (
                     NULL, NULL,
                     "nick '$nick', channel '$channel', server '$server'", 1));

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_message_batch_bytes
 *   irc_message_build_batch_tags
 *   irc_message_split_batch_line
 *   irc_message_new_batch
 */

TEST(IrcMessage, BatchHelpers)
{
    struct t_irc_message_split_context context;
    struct t_hashtable *hashtable;
    char *str, batch_ref[16 + 1], **multiline_args, **line_concat, msg[256];
    char line[1024];
    const char *ptr_args;
    int i, index_multiline_args, messages;

    /* irc_message_batch_bytes */
    LONGS_EQUAL(1, irc_message_batch_bytes (NULL, 0));
    LONGS_EQUAL(1, irc_message_batch_bytes ("", 0));
    LONGS_EQUAL(4, irc_message_batch_bytes ("abc", 0));
    LONGS_EQUAL(0, irc_message_batch_bytes (NULL, 1));
    LONGS_EQUAL(3, irc_message_batch_bytes ("abc", 1));

    /* irc_message_build_batch_tags */
    POINTERS_EQUAL(NULL, irc_message_build_batch_tags (NULL, NULL, 0));
    WEE_TEST_STR("@batch=ref ", irc_message_build_batch_tags ("ref", NULL, 0));
    WEE_TEST_STR("@batch=ref ", irc_message_build_batch_tags ("ref", "", 0));
    WEE_TEST_STR("@batch=ref;a=b;c=d ",
                 irc_message_build_batch_tags ("ref", "@a=b;c=d ", 0));
    WEE_TEST_STR("@batch=ref;draft/multiline-concat ",
                 irc_message_build_batch_tags ("ref", NULL, 1));
    WEE_TEST_STR("@batch=ref;draft/multiline-concat;a=b;c=d ",
                 irc_message_build_batch_tags ("ref", "@a=b;c=d ", 1));

    /* irc_message_split_batch_line */
    POINTERS_EQUAL(NULL,
                   irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                                 "test", -1, 512, 4096, NULL, NULL));
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              "test", -1, 512, 4096, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(1, messages);
    STRCMP_EQUAL("PRIVMSG #channel :test",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);
    for (i = 0; i < 200; i++)
        memcpy (line + (i * 5), "abcd ", 5);
    line[999] = '\0';
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              line, -1, 512, 4096, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(3, messages);
    /* Spaces are kept: the concatenation of messages is the line */
    line_concat = string_dyn_alloc (1024);
    CHECK(line_concat);
    for (i = 1; i <= messages; i++)
    {
        snprintf (msg, sizeof (msg), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, msg);
        CHECK(ptr_args);
        CHECK(ptr_args[0]);
        if (i < messages)
            CHECK(ptr_args[strlen (ptr_args) - 1] == ' ');
        string_dyn_concat (line_concat, ptr_args, -1);
    }
    STRCMP_EQUAL(line, *line_concat);
    string_dyn_free (line_concat, 1);
    hashtable_free (hashtable);
    /* Split disabled: the line is not split */
    hashtable = irc_message_split_batch_line (
        NULL, "PRIVMSG", "#channel", line, -1,
        IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED, 200, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(1, messages);
    STRCMP_EQUAL(line, (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);
    /* Max bytes too small: the line is split with the max length */
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              line, -1, 512, 1, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(3, messages);
    for (i = 1; i <= messages; i++)
    {
        snprintf (msg, sizeof (msg), "msg%d", i);
        CHECK(hashtable_get (hashtable, msg));
        CHECK(strlen ((const char *)hashtable_get (hashtable, msg)) <= 512);
    }
    hashtable_free (hashtable);
    /* Max bytes too small for any UTF-8 char: max length is not reduced */
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              "€€€", -1, 512, 3, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(1, messages);
    STRCMP_EQUAL("€€€", (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);
    /* Max bytes with room for one emoji (4 bytes) in each message */
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              "😀😀", -1, 512, 5, NULL, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(2, messages);
    STRCMP_EQUAL("😀", (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("😀", (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);
    /* Messages bigger than max bytes: the max length is reduced */
    hashtable = irc_message_split_batch_line (NULL, "PRIVMSG", "#channel",
                                              line, -1, 512, 200, NULL, &messages);
    CHECK(hashtable);
    CHECK(messages >= 5);
    for (i = 1; i <= messages; i++)
    {
        snprintf (msg, sizeof (msg), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, msg);
        CHECK(ptr_args);
        CHECK(irc_message_batch_bytes (ptr_args, 0) <= 200);
    }
    hashtable_free (hashtable);

    /* irc_message_new_batch */
    index_multiline_args = 1;
    irc_message_new_batch (NULL, NULL, NULL, 0, NULL, NULL);
    context.hashtable = hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL, NULL);
    CHECK(context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    multiline_args = string_dyn_alloc (64);
    CHECK(multiline_args);
    string_dyn_concat (multiline_args, "line 1\nline 2", -1);
    snprintf (batch_ref, sizeof (batch_ref), "%s", "abcdef");
    irc_message_new_batch (&context, "#channel", batch_ref, sizeof (batch_ref),
                           multiline_args, &index_multiline_args);
    LONGS_EQUAL(3, context.number);
    LONGS_EQUAL(2, index_multiline_args);
    STRCMP_EQUAL("", *multiline_args);
    STRCMP_EQUAL("BATCH -abcdef",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    STRCMP_EQUAL("line 1\nline 2",
                 (const char *)hashtable_get (context.hashtable,
                                              "multiline_args1"));
    LONGS_EQUAL(16, strlen (batch_ref));
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (context.hashtable, "msg2"));
    string_dyn_free (multiline_args, 1);
    hashtable_free (context.hashtable);
}

/*
 * Check that each multiline batch in a split hashtable has at most
 * "max_lines" messages and "max_bytes" bytes (message bodies + 1 byte per
 * message without tag "draft/multiline-concat"), that the first message of
 * a batch has no tag "draft/multiline-concat", that a message with this tag
 * is not empty, and that there are "expected_batches" batches.
 */

void
check_multiline_batches (struct t_hashtable *hashtable, int max_lines,
                         int max_bytes, int expected_batches)
{
    char key[32];
    const char *ptr_msg, *ptr_body;
    int i, in_batch, lines, bytes, batches, concat;

    in_batch = 0;
    lines = 0;
    bytes = 0;
    batches = 0;
    for (i = 1; ; i++)
    {
        snprintf (key, sizeof (key), "msg%d", i);
        ptr_msg = (const char *)hashtable_get (hashtable, key);
        if (!ptr_msg)
            break;
        if (strncmp (ptr_msg, "BATCH +", 7) == 0)
        {
            CHECK(!in_batch);
            in_batch = 1;
            lines = 0;
            bytes = 0;
            batches++;
        }
        else if (strncmp (ptr_msg, "BATCH -", 7) == 0)
        {
            CHECK(in_batch);
            CHECK(lines > 0);
            CHECK(lines <= max_lines);
            CHECK(bytes <= max_bytes);
            in_batch = 0;
        }
        else
        {
            CHECK(in_batch);
            ptr_body = strstr (ptr_msg, " :");
            CHECK(ptr_body);
            concat = (strncmp (ptr_msg, "@batch=", 7) == 0)
                && strstr (ptr_msg, ";draft/multiline-concat")
                && (strstr (ptr_msg, ";draft/multiline-concat") < ptr_body);
            if (concat)
            {
                CHECK(lines > 0);
                /* not empty and not only spaces */
                CHECK(ptr_body[2 + strspn (ptr_body + 2, " ")]);
            }
            bytes += strlen (ptr_body + 2) + ((concat) ? 0 : 1);
            lines++;
        }
    }
    CHECK(!in_batch);
    LONGS_EQUAL(expected_batches, batches);
}

/*
 * Test functions:
 *   irc_message_split_string (max length smaller than a char)
 */

TEST(IrcMessage, SplitStringTinyMaxLength)
{
    struct t_irc_message_split_context context;
    char long_text[601];

    context.hashtable = hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL, NULL);
    CHECK(context.hashtable);

    /* 2 bytes for arguments (16 - 14), "€" has 3 bytes */
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "a€b", "", ' ', 0,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(4, context.number);
    STRCMP_EQUAL("PRIVMSG #c :a",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #c :€",
                 (const char *)hashtable_get (context.hashtable, "msg2"));
    STRCMP_EQUAL("PRIVMSG #c :b",
                 (const char *)hashtable_get (context.hashtable, "msg3"));

    /* 3 bytes for arguments (17 - 14), emoji has 4 bytes */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "😀😀",
                                             "", ' ', 0, -1, 17,
                                             IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("PRIVMSG #c :😀",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #c :😀",
                 (const char *)hashtable_get (context.hashtable, "msg2"));

    /* Delimiters at beginning, then text too long: no empty message */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", " abc", "", ' ', 0,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("PRIVMSG #c :ab",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #c :c",
                 (const char *)hashtable_get (context.hashtable, "msg2"));
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "  abc", "", ' ', 0,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("PRIVMSG #c :ab",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #c :c",
                 (const char *)hashtable_get (context.hashtable, "msg2"));
    /* Only delimiters, longer than max length: they are sent as-is */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "   ", "", ' ', 0,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(2, context.number);
    STRCMP_EQUAL("PRIVMSG #c :  ",
                 (const char *)hashtable_get (context.hashtable, "msg1"));
    memset (long_text, 'x', 600);
    long_text[0] = ' ';
    long_text[600] = '\0';
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", long_text, "", ' ', 0,
                                             -1, 512, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    /* 498 bytes for arguments (512 - 14): 599 "x" in 2 messages */
    STRNCMP_EQUAL("PRIVMSG #c :x",
                  (const char *)hashtable_get (context.hashtable, "msg1"),
                  13);
    LONGS_EQUAL(12 + 498,
                strlen ((const char *)hashtable_get (context.hashtable,
                                                     "msg1")));
    LONGS_EQUAL(12 + 101,
                strlen ((const char *)hashtable_get (context.hashtable,
                                                     "msg2")));

    /* Keep delimiter: split after the space, which is kept */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "ab cd", "", ' ', 1,
                                             -1, 17, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("ab ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("cd",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /* Keep delimiter: a space that does not fit is not used to split */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "ab c", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("ab",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL(" c",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /*
     * Keep delimiter: only spaces fit in max length, they are skipped except
     * the last one
     */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "  abc", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL(" a",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("bc",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "ab  c", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("ab",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL(" c",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "a     b", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("a ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL(" b",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /* Keep delimiter: a single space with a char bigger than max length */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "ab €", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("ab",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL(" €",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /* Keep delimiter: trailing spaces after the first message are dropped */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "ab   ", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(2, context.number);
    STRCMP_EQUAL("ab",
                 (const char *)hashtable_get (context.hashtable, "args1"));

    /* Keep delimiter: only spaces, longer than max length */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "   ", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(2, context.number);
    STRCMP_EQUAL("  ",
                 (const char *)hashtable_get (context.hashtable, "args1"));

    /* Keep delimiter: char bigger than max length */
    hashtable_remove_all (context.hashtable);
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (&context, NULL, NULL, "PRIVMSG",
                                             "#c", ":", "a €", "", ' ', 1,
                                             -1, 16, IRC_MESSAGE_SPLIT_PLAIN));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("a ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("€",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    hashtable_free (context.hashtable);
}

/*
 * Test functions:
 *   irc_message_split_get_msg_max_length
 *   irc_message_split_get_max_length_nick_user_host
 *   irc_message_split_get_privmsg_max_length
 */

TEST(IrcMessage, SplitGetMaxLength)
{
    struct t_irc_server *server;
    struct t_hashtable *hashtable;
    char msg[1024];

    server = irc_server_alloc ("test_split_max");
    CHECK(server);

    LONGS_EQUAL(512, irc_message_split_get_msg_max_length (NULL));
    LONGS_EQUAL(512, irc_message_split_get_msg_max_length (server));
    server->msg_max_length = 1024;
    LONGS_EQUAL(1024, irc_message_split_get_msg_max_length (server));
    server->msg_max_length = 0;

    /* ":" + 16 + "!" + 10 + "@" + 63 + " " */
    LONGS_EQUAL(93, irc_message_split_get_max_length_nick_user_host (NULL));
    LONGS_EQUAL(93, irc_message_split_get_max_length_nick_user_host (server));
    server->nick_max_length = 32;
    LONGS_EQUAL(109,
                irc_message_split_get_max_length_nick_user_host (server));

    /* 510 - 93 - "PRIVMSG " - target - " " - ":" */
    LONGS_EQUAL(403, irc_message_split_get_privmsg_max_length (NULL, "nick"));
    LONGS_EQUAL(408, irc_message_split_get_privmsg_max_length (NULL, NULL));
    LONGS_EQUAL(387,
                irc_message_split_get_privmsg_max_length (server, "nick"));

    /* Text with the max length is not split, one more char is split. */
    snprintf (msg, sizeof (msg), "PRIVMSG nick :%0387d", 0);
    /* Message received by the nick: ":nick!user@host " + msg + "\r\n". */
    LONGS_EQUAL(512, 109 + strlen (msg) + 2);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("1", (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);
    snprintf (msg, sizeof (msg), "PRIVMSG nick :%0388d", 0);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);

    /* Very long target. */
    memset (msg, 'a', 600);
    msg[600] = '\0';
    LONGS_EQUAL(0, irc_message_split_get_privmsg_max_length (server, msg));

    /* Split disabled. */
    config_file_option_set (
        irc_config_server_default[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH],
        "0", 1);
    LONGS_EQUAL(IRC_MESSAGE_SPLIT_MAX_LENGTH_DISABLED,
                irc_message_split_get_msg_max_length (server));
    LONGS_EQUAL(-1, irc_message_split_get_privmsg_max_length (server, "nick"));
    LONGS_EQUAL(403, irc_message_split_get_privmsg_max_length (NULL, "nick"));
    config_file_option_unset (
        irc_config_server_default[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_message_split_add
 *   irc_message_split_string
 *   irc_message_split_join
 *   irc_message_split_privmsg_notice
 *   irc_message_split_005
 *   irc_message_split
 */

TEST(IrcMessage, Split)
{
    struct t_irc_server *server;
    struct t_hashtable *hashtable;
    const char *ptr_msg, *pos1, *pos2;
    char batch_ref[512], msg[4096], long_line1[1300], long_line2[600];
    char *long_text;
    int i, j, old_nick_max_length;

    server = irc_server_alloc ("test_split_msg");
    CHECK(server);

    /* NULL server, NULL message */
    hashtable = irc_message_split (NULL, NULL);
    CHECK(hashtable);
    LONGS_EQUAL(1, hashtable->items_count);
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);

    /* NULL message */
    hashtable = irc_message_split (server, NULL);
    CHECK(hashtable);
    LONGS_EQUAL(1, hashtable->items_count);
    STRCMP_EQUAL("0",
                 (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);

    /* Empty message: no split */
    hashtable = irc_message_split (server, "");
    CHECK(hashtable);
    LONGS_EQUAL(2, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "msg1"));
    hashtable_free (hashtable);

    /* AUTHENTICATE with small content: no split */
    hashtable = irc_message_split (server, "AUTHENTICATE +");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE +",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("+",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* AUTHENTICATE with small content: no split */
    hashtable = irc_message_split (server, "AUTHENTICATE ABCDEFGH");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE ABCDEFGH",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("ABCDEFGH",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* AUTHENTICATE with small content: no split */
    hashtable = irc_message_split (server, "AUTHENTICATE " STRING_200);
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE " STRING_200,
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL(STRING_200,
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* AUTHENTICATE: 1 split */
    hashtable = irc_message_split (server, "AUTHENTICATE " STRING_400);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE " STRING_400,
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL(STRING_400,
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("AUTHENTICATE +",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("+",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* AUTHENTICATE: 3 splits */
    hashtable = irc_message_split (server, "AUTHENTICATE " STRING_1000);
    CHECK(hashtable);
    LONGS_EQUAL(7, hashtable->items_count);
    STRCMP_EQUAL("3",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST"
                 "UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA"
                 "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH"
                 "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO"
                 "PQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUV"
                 "WXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABC"
                 "DEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFG"
                 "HIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMN"
                 "OPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTU"
                 "VWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB"
                 "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI"
                 "JKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP"
                 "QRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("AUTHENTICATE KLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD"
                 "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJK"
                 "LMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQR"
                 "STUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXY"
                 "ZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF"
                 "GHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLM"
                 "NOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("KLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQ"
                 "RSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWX"
                 "YZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDE"
                 "FGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKL"
                 "MNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRS"
                 "TUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZ"
                 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST",
                 (const char *)hashtable_get (hashtable, "args2"));
    STRCMP_EQUAL("AUTHENTICATE UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMN"
                 "OPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTU"
                 "VWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB"
                 "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKL",
                 (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA"
                 "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH"
                 "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO"
                 "PQRSTUVWXYZABCDEFGHIJKL",
                 (const char *)hashtable_get (hashtable, "args3"));
    hashtable_free (hashtable);

    /* AUTHENTICATE: 4 splits */
    hashtable = irc_message_split (server, "AUTHENTICATE " STRING_1200);
    CHECK(hashtable);
    LONGS_EQUAL(9, hashtable->items_count);
    STRCMP_EQUAL("4",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("AUTHENTICATE ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST"
                 "UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA"
                 "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH"
                 "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO"
                 "PQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUV"
                 "WXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABC"
                 "DEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFG"
                 "HIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMN"
                 "OPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTU"
                 "VWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB"
                 "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI"
                 "JKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP"
                 "QRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("AUTHENTICATE KLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD"
                 "EFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJK"
                 "LMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQR"
                 "STUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXY"
                 "ZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEF"
                 "GHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLM"
                 "NOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("KLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQ"
                 "RSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWX"
                 "YZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDE"
                 "FGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKL"
                 "MNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRS"
                 "TUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZ"
                 "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRST",
                 (const char *)hashtable_get (hashtable, "args2"));
    STRCMP_EQUAL("AUTHENTICATE UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMN"
                 "OPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTU"
                 "VWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZAB"
                 "CDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI"
                 "JKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOP"
                 "QRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVW"
                 "XYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD",
                 (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("UVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZA"
                 "BCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGH"
                 "IJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNO"
                 "PQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUV"
                 "WXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABC"
                 "DEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJ"
                 "KLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCD",
                 (const char *)hashtable_get (hashtable, "args3"));
    STRCMP_EQUAL("AUTHENTICATE +",
                 (const char *)hashtable_get (hashtable, "msg4"));
    STRCMP_EQUAL("+",
                 (const char *)hashtable_get (hashtable, "args4"));
    hashtable_free (hashtable);

    /* ISON with small content: no split */
    hashtable = irc_message_split (server, "ISON :nick1 nick2");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("ISON :nick1 nick2",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick1 nick2",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* ISON with 512 bytes of content: 1 split */
    hashtable = irc_message_split (server, "ISON :" NICKS_512_SPACE);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("ISON :nick01 nick02 nick03 nick04 nick05 nick06 nick07 nick"
                 "08 nick09 nick10 nick11 nick12 nick13 nick14 nick15 nick16 "
                 "nick17 nick18 nick19 nick20 nick21 nick22 nick23 nick24 nic"
                 "k25 nick26 nick27 nick28 nick29 nick30 nick31 nick32 nick33"
                 " nick34 nick35 nick36 nick37 nick38 nick39 nick40 nick41 ni"
                 "ck42 nick43 nick44 nick45 nick46 nick47 nick48 nick49 nick5"
                 "0 nick51 nick52 nick53 nick54 nick55 nick56 nick57 nick58",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick01 nick02 nick03 nick04 nick05 nick06 nick07 nick08 nic"
                 "k09 nick10 nick11 nick12 nick13 nick14 nick15 nick16 nick17"
                 " nick18 nick19 nick20 nick21 nick22 nick23 nick24 nick25 ni"
                 "ck26 nick27 nick28 nick29 nick30 nick31 nick32 nick33 nick3"
                 "4 nick35 nick36 nick37 nick38 nick39 nick40 nick41 nick42 n"
                 "ick43 nick44 nick45 nick46 nick47 nick48 nick49 nick50 nick"
                 "51 nick52 nick53 nick54 nick55 nick56 nick57 nick58",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("ISON :nick59 nick60 nick61 nick62 nick63 nick64 nick65 nick"
                 "66 nick67 nick68 nick69 nick70 nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("nick59 nick60 nick61 nick62 nick63 nick64 nick65 nick66 nic"
                 "k67 nick68 nick69 nick70 nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* JOIN with small content: no split */
    hashtable = irc_message_split (server, "JOIN #channel1,#channel2");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("JOIN #channel1,#channel2",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("#channel1,#channel2",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* JOIN with 512 bytes of content: 1 split */
    hashtable = irc_message_split (server, "JOIN " CHANNELS_512);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("JOIN #channel01,#channel02,#channel03,#channel04,#channel05"
                 ",#channel06,#channel07,#channel08,#channel09,#channel10,#ch"
                 "annel11,#channel12,#channel13,#channel14,#channel15,#channe"
                 "l16,#channel17,#channel18,#channel19,#channel20,#channel21,"
                 "#channel22,#channel23,#channel24,#channel25,#channel26,#cha"
                 "nnel27,#channel28,#channel29,#channel30,#channel31,#channel"
                 "32,#channel33,#channel34,#channel35,#channel36,#channel37,#"
                 "channel38,#channel39,#channel40,#channel41,#channel42,#chan"
                 "nel43,#channel44,#channel45",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("#channel01,#channel02,#channel03,#channel04,#channel05,#cha"
                 "nnel06,#channel07,#channel08,#channel09,#channel10,#channel"
                 "11,#channel12,#channel13,#channel14,#channel15,#channel16,#"
                 "channel17,#channel18,#channel19,#channel20,#channel21,#chan"
                 "nel22,#channel23,#channel24,#channel25,#channel26,#channel2"
                 "7,#channel28,#channel29,#channel30,#channel31,#channel32,#c"
                 "hannel33,#channel34,#channel35,#channel36,#channel37,#chann"
                 "el38,#channel39,#channel40,#channel41,#channel42,#channel43"
                 ",#channel44,#channel45",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("JOIN #channel46,#cha47",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("#channel46,#cha47",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* JOIN with 512 bytes of content and 3 keys: 1 split */
    hashtable = irc_message_split (server,
                                   "JOIN "
                                   CHANNELS_512
                                   " key1,key2,key3");
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("JOIN #channel01,#channel02,#channel03,#channel04,#channel05"
                 ",#channel06,#channel07,#channel08,#channel09,#channel10,#ch"
                 "annel11,#channel12,#channel13,#channel14,#channel15,#channe"
                 "l16,#channel17,#channel18,#channel19,#channel20,#channel21,"
                 "#channel22,#channel23,#channel24,#channel25,#channel26,#cha"
                 "nnel27,#channel28,#channel29,#channel30,#channel31,#channel"
                 "32,#channel33,#channel34,#channel35,#channel36,#channel37,#"
                 "channel38,#channel39,#channel40,#channel41,#channel42,#chan"
                 "nel43,#channel44 key1,key2,key3",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("#channel01,#channel02,#channel03,#channel04,#channel05,#cha"
                 "nnel06,#channel07,#channel08,#channel09,#channel10,#channel"
                 "11,#channel12,#channel13,#channel14,#channel15,#channel16,#"
                 "channel17,#channel18,#channel19,#channel20,#channel21,#chan"
                 "nel22,#channel23,#channel24,#channel25,#channel26,#channel2"
                 "7,#channel28,#channel29,#channel30,#channel31,#channel32,#c"
                 "hannel33,#channel34,#channel35,#channel36,#channel37,#chann"
                 "el38,#channel39,#channel40,#channel41,#channel42,#channel43"
                 ",#channel44 key1,key2,key3",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("JOIN #channel45,#channel46,#cha47",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("#channel45,#channel46,#cha47",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /*
     * JOIN with a list of channels and keys larger than 16384 bytes: the
     * message is split into multiple parts; this used to trigger a stack
     * buffer overflow when concatenating the keys to the message, due to
     * the use of fixed-size internal buffers (regression test).
     */
    {
        char **input, **exp_channels, **exp_keys, **got_channels, **got_keys;
        char channel[64], key[64], str_key[32];
        const char *ptr_args, *pos_space;
        int i, old_msg_max_length;

        input = string_dyn_alloc (65536);
        exp_channels = string_dyn_alloc (65536);
        exp_keys = string_dyn_alloc (65536);
        got_channels = string_dyn_alloc (65536);
        got_keys = string_dyn_alloc (65536);
        CHECK(input);
        CHECK(exp_channels);
        CHECK(exp_keys);
        CHECK(got_channels);
        CHECK(got_keys);
        string_dyn_copy (input, "JOIN ");
        for (i = 0; i < 3000; i++)
        {
            snprintf (channel, sizeof (channel), "#channel%05d", i);
            string_dyn_concat (input, (i == 0) ? "" : ",", -1);
            string_dyn_concat (input, channel, -1);
            string_dyn_concat (exp_channels, (i == 0) ? "" : ",", -1);
            string_dyn_concat (exp_channels, channel, -1);
        }
        for (i = 0; i < 3000; i++)
        {
            snprintf (key, sizeof (key), "key%05d", i);
            string_dyn_concat (input, (i == 0) ? " " : ",", -1);
            string_dyn_concat (input, key, -1);
            string_dyn_concat (exp_keys, (i == 0) ? "" : ",", -1);
            string_dyn_concat (exp_keys, key, -1);
        }
        /* Force a max length greater than the old 16384 bytes buffers. */
        old_msg_max_length = server->msg_max_length;
        server->msg_max_length = 20000;
        hashtable = irc_message_split (server, *input);
        server->msg_max_length = old_msg_max_length;
        CHECK(hashtable);
        /* Rebuild the channels and keys from all the split messages. */
        i = 1;
        while (1)
        {
            snprintf (str_key, sizeof (str_key), "args%d", i);
            ptr_args = (const char *)hashtable_get (hashtable, str_key);
            if (!ptr_args)
                break;
            pos_space = strchr (ptr_args, ' ');
            CHECK(pos_space);
            if (i > 1)
            {
                string_dyn_concat (got_channels, ",", -1);
                string_dyn_concat (got_keys, ",", -1);
            }
            string_dyn_concat (got_channels, ptr_args,
                               (int)(pos_space - ptr_args));
            string_dyn_concat (got_keys, pos_space + 1, -1);
            i++;
        }
        /* The message must have been split into at least two parts. */
        CHECK(i > 2);
        STRCMP_EQUAL(*exp_channels, *got_channels);
        STRCMP_EQUAL(*exp_keys, *got_keys);
        hashtable_free (hashtable);
        string_dyn_free (input, 1);
        string_dyn_free (exp_channels, 1);
        string_dyn_free (exp_keys, 1);
        string_dyn_free (got_channels, 1);
        string_dyn_free (got_keys, 1);
    }

    /* MONITOR with small content: no split */
    hashtable = irc_message_split (server, "MONITOR + nick1,nick2");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("MONITOR + nick1,nick2",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick1,nick2",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* MONITOR with 512 bytes of content: 1 split */
    hashtable = irc_message_split (server, "MONITOR + " NICKS_512_COMMA);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("MONITOR + nick01,nick02,nick03,nick04,nick05,nick06,nick07,"
                 "nick08,nick09,nick10,nick11,nick12,nick13,nick14,nick15,nic"
                 "k16,nick17,nick18,nick19,nick20,nick21,nick22,nick23,nick24"
                 ",nick25,nick26,nick27,nick28,nick29,nick30,nick31,nick32,ni"
                 "ck33,nick34,nick35,nick36,nick37,nick38,nick39,nick40,nick4"
                 "1,nick42,nick43,nick44,nick45,nick46,nick47,nick48,nick49,n"
                 "ick50,nick51,nick52,nick53,nick54,nick55,nick56,nick57,nick"
                 "58",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick01,nick02,nick03,nick04,nick05,nick06,nick07,nick08,nic"
                 "k09,nick10,nick11,nick12,nick13,nick14,nick15,nick16,nick17"
                 ",nick18,nick19,nick20,nick21,nick22,nick23,nick24,nick25,ni"
                 "ck26,nick27,nick28,nick29,nick30,nick31,nick32,nick33,nick3"
                 "4,nick35,nick36,nick37,nick38,nick39,nick40,nick41,nick42,n"
                 "ick43,nick44,nick45,nick46,nick47,nick48,nick49,nick50,nick"
                 "51,nick52,nick53,nick54,nick55,nick56,nick57,nick58",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("MONITOR + nick59,nick60,nick61,nick62,nick63,nick64,nick65,"
                 "nick66,nick67,nick68,nick69,nick70,nick71,nick72,nick__73",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("nick59,nick60,nick61,nick62,nick63,nick64,nick65,nick66,nic"
                 "k67,nick68,nick69,nick70,nick71,nick72,nick__73",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* MONITOR with 512 bytes of content (invalid, no action): 1 split */
    hashtable = irc_message_split (server, "MONITOR :" NICKS_512_COMMA);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("MONITOR :nick01,nick02,nick03,nick04,nick05,nick06,nick07,n"
                 "ick08,nick09,nick10,nick11,nick12,nick13,nick14,nick15,nick"
                 "16,nick17,nick18,nick19,nick20,nick21,nick22,nick23,nick24,"
                 "nick25,nick26,nick27,nick28,nick29,nick30,nick31,nick32,nic"
                 "k33,nick34,nick35,nick36,nick37,nick38,nick39,nick40,nick41"
                 ",nick42,nick43,nick44,nick45,nick46,nick47,nick48,nick49,ni"
                 "ck50,nick51,nick52,nick53,nick54,nick55,nick56,nick57,nick5"
                 "8",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick01,nick02,nick03,nick04,nick05,nick06,nick07,nick08,nic"
                 "k09,nick10,nick11,nick12,nick13,nick14,nick15,nick16,nick17"
                 ",nick18,nick19,nick20,nick21,nick22,nick23,nick24,nick25,ni"
                 "ck26,nick27,nick28,nick29,nick30,nick31,nick32,nick33,nick3"
                 "4,nick35,nick36,nick37,nick38,nick39,nick40,nick41,nick42,n"
                 "ick43,nick44,nick45,nick46,nick47,nick48,nick49,nick50,nick"
                 "51,nick52,nick53,nick54,nick55,nick56,nick57,nick58",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("MONITOR :nick59,nick60,nick61,nick62,nick63,nick64,nick65,n"
                 "ick66,nick67,nick68,nick69,nick70,nick71,nick72,nick__73",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("nick59,nick60,nick61,nick62,nick63,nick64,nick65,nick66,nic"
                 "k67,nick68,nick69,nick70,nick71,nick72,nick__73",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* PONG: no split */
    hashtable = irc_message_split (server, "PONG");
    CHECK(hashtable);
    LONGS_EQUAL(2, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PONG",
                 (const char *)hashtable_get (hashtable, "msg1"));
    hashtable_free (hashtable);

    /* PRIVMSG with no content: no split (not allowed) */
    hashtable = irc_message_split (server, "PRIVMSG #channel :");
    CHECK(hashtable);
    LONGS_EQUAL(0, hashtable->items_count);
    hashtable_free (hashtable);

    /* PRIVMSG with small content: no split */
    hashtable = irc_message_split (server, "PRIVMSG #channel :test");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :test",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("test",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* PRIVMSG with small content but inconsistent max length: no split */
    old_nick_max_length = server->nick_max_length;
    server->nick_max_length = 4096;
    hashtable = irc_message_split (server, "PRIVMSG #channel :test");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :test",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("test",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);
    server->nick_max_length = old_nick_max_length;

    /* PRIVMSG with 512 bytes of content: 1 split */
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :" LOREM_IPSUM_512);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :Lorem ipsum dolor sit amet, consectetur a"
                 "dipiscing elit. Fusce auctor ac leo ut maximus. Curabitur v"
                 "estibulum facilisis neque, vitae sodales elit pulvinar ac. "
                 "Mauris suscipit pharetra metus eu hendrerit. Proin viverra "
                 "ligula ut nibh malesuada, vel vehicula leo pulvinar. Nullam"
                 " tellus dolor, posuere sed orci in, pretium fermentum ante."
                 " Donec a quam vulputate, fermentum nisi nec, convallis sapi"
                 "en.",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Fu"
                 "sce auctor ac leo ut maximus. Curabitur vestibulum facilisi"
                 "s neque, vitae sodales elit pulvinar ac. Mauris suscipit ph"
                 "aretra metus eu hendrerit. Proin viverra ligula ut nibh mal"
                 "esuada, vel vehicula leo pulvinar. Nullam tellus dolor, pos"
                 "uere sed orci in, pretium fermentum ante. Donec a quam vulp"
                 "utate, fermentum nisi nec, convallis sapien.",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("PRIVMSG #channel :Vestibulum malesuada dui eget iaculis sag"
                 "ittis. Praesent egestas non ex quis blandit. Maecenas quis "
                 "leo nunc. In.",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("Vestibulum malesuada dui eget iaculis sagittis. Praesent eg"
                 "estas non ex quis blandit. Maecenas quis leo nunc. In.",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* PRIVMSG with tags and host and 512 bytes of content: 1 split */
    hashtable = irc_message_split (server,
                                   "@tag1=value1;tag2=value2;tag3=value3 "
                                   ":nick!user@host "
                                   "PRIVMSG #channel :" LOREM_IPSUM_512);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("@tag1=value1;tag2=value2;tag3=value3 :nick!user@host PRIVMS"
                 "G #channel :Lorem ipsum dolor sit amet, consectetur adipisc"
                 "ing elit. Fusce auctor ac leo ut maximus. Curabitur vestibu"
                 "lum facilisis neque, vitae sodales elit pulvinar ac. Mauris"
                 " suscipit pharetra metus eu hendrerit. Proin viverra ligula"
                 " ut nibh malesuada, vel vehicula leo pulvinar. Nullam tellu"
                 "s dolor, posuere sed orci in, pretium fermentum ante. Donec"
                 " a quam vulputate, fermentum nisi nec, convallis sapien.",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Fu"
                 "sce auctor ac leo ut maximus. Curabitur vestibulum facilisi"
                 "s neque, vitae sodales elit pulvinar ac. Mauris suscipit ph"
                 "aretra metus eu hendrerit. Proin viverra ligula ut nibh mal"
                 "esuada, vel vehicula leo pulvinar. Nullam tellus dolor, pos"
                 "uere sed orci in, pretium fermentum ante. Donec a quam vulp"
                 "utate, fermentum nisi nec, convallis sapien.",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("@tag1=value1;tag2=value2;tag3=value3 :nick!user@host PRIVMS"
                 "G #channel :Vestibulum malesuada dui eget iaculis sagittis."
                 " Praesent egestas non ex quis blandit. Maecenas quis leo nu"
                 "nc. In.",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("Vestibulum malesuada dui eget iaculis sagittis. Praesent eg"
                 "estas non ex quis blandit. Maecenas quis leo nunc. In.",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* PRIVMSG with "\001ACTION\001": no split */
    hashtable = irc_message_split (server, "PRIVMSG #channel :\001ACTION\001");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :\001ACTION\001",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* PRIVMSG with "\001ACTION test\001": no split */
    hashtable = irc_message_split (server, "PRIVMSG #channel :\001ACTION test\001");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :\001ACTION test\001",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("test",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* PRIVMSG with "\001ACTION " + 512 bytes + "\001": 1 split */
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :"
                                   "\001ACTION " LOREM_IPSUM_512 "\001");
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :\001ACTION Lorem ipsum dolor sit"
                 " amet, consectetur adipiscing elit. Fusce auctor ac leo ut "
                 "maximus. Curabitur vestibulum facilisis neque, vitae sodale"
                 "s elit pulvinar ac. Mauris suscipit pharetra metus eu hendr"
                 "erit. Proin viverra ligula ut nibh malesuada, vel vehicula "
                 "leo pulvinar. Nullam tellus dolor, posuere sed orci in, pre"
                 "tium fermentum ante. Donec a quam vulputate, fermentum nisi"
                 " nec, convallis\001",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Fu"
                 "sce auctor ac leo ut maximus. Curabitur vestibulum facilisi"
                 "s neque, vitae sodales elit pulvinar ac. Mauris suscipit ph"
                 "aretra metus eu hendrerit. Proin viverra ligula ut nibh mal"
                 "esuada, vel vehicula leo pulvinar. Nullam tellus dolor, pos"
                 "uere sed orci in, pretium fermentum ante. Donec a quam vulp"
                 "utate, fermentum nisi nec, convallis",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("PRIVMSG #channel :\001ACTION sapien. Vestibulum ma"
                 "lesuada dui eget iaculis sagittis. Praesent egestas non ex "
                 "quis blandit. Maecenas quis leo nunc. In.\001",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("sapien. Vestibulum malesuada dui eget iaculis sagittis. Pra"
                 "esent egestas non ex quis blandit. Maecenas quis leo nunc. "
                 "In.",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* PRIVMSG with 1024 bytes of content: 2 splits */
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :" LOREM_IPSUM_1024);
    CHECK(hashtable);
    LONGS_EQUAL(7, hashtable->items_count);
    STRCMP_EQUAL("3",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :Lorem ipsum dolor sit amet, consectetur a"
                 "dipiscing elit. Fusce auctor ac leo ut maximus. Curabitur v"
                 "estibulum facilisis neque, vitae sodales elit pulvinar ac. "
                 "Mauris suscipit pharetra metus eu hendrerit. Proin viverra "
                 "ligula ut nibh malesuada, vel vehicula leo pulvinar. Nullam"
                 " tellus dolor, posuere sed orci in, pretium fermentum ante."
                 " Donec a quam vulputate, fermentum nisi nec, convallis sapi"
                 "en.",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Fu"
                 "sce auctor ac leo ut maximus. Curabitur vestibulum facilisi"
                 "s neque, vitae sodales elit pulvinar ac. Mauris suscipit ph"
                 "aretra metus eu hendrerit. Proin viverra ligula ut nibh mal"
                 "esuada, vel vehicula leo pulvinar. Nullam tellus dolor, pos"
                 "uere sed orci in, pretium fermentum ante. Donec a quam vulp"
                 "utate, fermentum nisi nec, convallis sapien.",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("PRIVMSG #channel :Vestibulum malesuada dui eget iaculis sag"
                 "ittis. Praesent egestas non ex quis blandit. Maecenas quis "
                 "leo nunc. Integer eget tincidunt sapien, id lobortis libero"
                 ". Aliquam posuere turpis in libero luctus pharetra. Vestibu"
                 "lum dui augue, volutpat ultricies laoreet in, varius sodale"
                 "s ante. Ut nec urna non lacus bibendum scelerisque. Nullam "
                 "convallis aliquet lectus interdum volutpat. Phasellus lacus",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("Vestibulum malesuada dui eget iaculis sagittis. Praesent eg"
                 "estas non ex quis blandit. Maecenas quis leo nunc. Integer "
                 "eget tincidunt sapien, id lobortis libero. Aliquam posuere "
                 "turpis in libero luctus pharetra. Vestibulum dui augue, vol"
                 "utpat ultricies laoreet in, varius sodales ante. Ut nec urn"
                 "a non lacus bibendum scelerisque. Nullam convallis aliquet "
                 "lectus interdum volutpat. Phasellus lacus",
                 (const char *)hashtable_get (hashtable, "args2"));
    STRCMP_EQUAL("PRIVMSG #channel :tortor, elementum hendrerit lobortis ac, "
                 "commodo id augue. Morbi imperdiet interdum consequat. Mauri"
                 "s purus lectus, ultrices sed velit et, pretium rhoncus erat"
                 ". Pellentesque pellentesque efficitur nisl quis sodales. Na"
                 "m hendreri.",
                 (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("tortor, elementum hendrerit lobortis ac, commodo id augue. "
                 "Morbi imperdiet interdum consequat. Mauris purus lectus, ul"
                 "trices sed velit et, pretium rhoncus erat. Pellentesque pel"
                 "lentesque efficitur nisl quis sodales. Nam hendreri.",
                 (const char *)hashtable_get (hashtable, "args3"));
    hashtable_free (hashtable);

    /* PRIVMSG with multiline: BATCH is used */
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (server, "PRIVMSG #channel :test\n\nline 3");
    CHECK(hashtable);
    LONGS_EQUAL(12, hashtable->items_count);
    STRCMP_EQUAL("5",
                 (const char *)hashtable_get (hashtable, "count"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg1"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args1"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :test", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args2"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("", (const char *)hashtable_get (hashtable, "args3"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :line 3", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    STRCMP_EQUAL("line 3", (const char *)hashtable_get (hashtable, "args4"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg5"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args5"));
    STRCMP_EQUAL("test\n\nline 3",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /* PRIVMSG with tags and multiline: BATCH is used, tags kept on each line */
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (
        server,
        "@tag1=value1;tag2=value2 PRIVMSG #channel :test\n\nline 3");
    CHECK(hashtable);
    LONGS_EQUAL(12, hashtable->items_count);
    STRCMP_EQUAL("5",
                 (const char *)hashtable_get (hashtable, "count"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg1"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args1"));
    snprintf (msg, sizeof (msg),
              "@batch=%s;tag1=value1;tag2=value2 PRIVMSG #channel :test",
              batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args2"));
    snprintf (msg, sizeof (msg),
              "@batch=%s;tag1=value1;tag2=value2 PRIVMSG #channel :",
              batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("", (const char *)hashtable_get (hashtable, "args3"));
    snprintf (msg, sizeof (msg),
              "@batch=%s;tag1=value1;tag2=value2 PRIVMSG #channel :line 3",
              batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    STRCMP_EQUAL("line 3", (const char *)hashtable_get (hashtable, "args4"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg5"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args5"));
    STRCMP_EQUAL("test\n\nline 3",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /* NOTICE with multiline: BATCH is used */
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (server, "NOTICE #channel :\ntest\nline 2");
    CHECK(hashtable);
    LONGS_EQUAL(12, hashtable->items_count);
    STRCMP_EQUAL("5",
                 (const char *)hashtable_get (hashtable, "count"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg1"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args1"));
    snprintf (msg, sizeof (msg),
              "@batch=%s NOTICE #channel :", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("", (const char *)hashtable_get (hashtable, "args2"));
    snprintf (msg, sizeof (msg),
              "@batch=%s NOTICE #channel :test", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args3"));
    snprintf (msg, sizeof (msg),
              "@batch=%s NOTICE #channel :line 2", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    STRCMP_EQUAL("line 2", (const char *)hashtable_get (hashtable, "args4"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg5"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args5"));
    STRCMP_EQUAL("\ntest\nline 2",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /* PRIVMSG with multiline exceeding "max-lines" */
    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;
    server->multiline_max_lines = 3;
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (
        server,
        "PRIVMSG #channel :test\nline 2\nline 3\nline 4");
    CHECK(hashtable);
    LONGS_EQUAL(19, hashtable->items_count);
    STRCMP_EQUAL("8",
                 (const char *)hashtable_get (hashtable, "count"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg1"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args1"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :test", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args2"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :line 2", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("line 2", (const char *)hashtable_get (hashtable, "args3"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :line 3", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    STRCMP_EQUAL("line 3", (const char *)hashtable_get (hashtable, "args4"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg5"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args5"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg6");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg6"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args6"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :line 4", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg7"));
    STRCMP_EQUAL("line 4", (const char *)hashtable_get (hashtable, "args7"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg8"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args8"));
    STRCMP_EQUAL("test\nline 2\nline 3",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    STRCMP_EQUAL("line 4",
                 (const char *)hashtable_get (hashtable, "multiline_args2"));
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /*
     * PRIVMSG with multiline exceeding "max-bytes" (bytes counted: body of
     * each message + 1)
     */
    server->multiline_max_bytes = 75;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (
        server,
        "PRIVMSG #channel :test\n"
        "this is a loooooooooooooooong line 2\n"
        "this is a loooooooooooooooong line 3\n"
        "this is a loooooooooooooooong line 4");
    CHECK(hashtable);
    LONGS_EQUAL(19, hashtable->items_count);
    STRCMP_EQUAL("8", (const char *)hashtable_get (hashtable, "count"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg1"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args1"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :test", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args2"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :this is a loooooooooooooooong line 2", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("this is a loooooooooooooooong line 2", (const char *)hashtable_get (hashtable, "args3"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args4"));
    ptr_msg = (const char *)hashtable_get (hashtable, "msg5");
    CHECK(ptr_msg);
    STRNCMP_EQUAL("BATCH +", ptr_msg, 7);
    pos1 = ptr_msg + 7;
    pos2 = strchr (pos1, ' ');
    CHECK(pos2);
    memcpy (batch_ref, pos1, pos2 - pos1);
    batch_ref[pos2 - pos1] = '\0';
    snprintf (msg, sizeof (msg),
              "BATCH +%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg5"));
    snprintf (msg, sizeof (msg),
              "+%s draft/multiline #channel", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args5"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :this is a loooooooooooooooong line 3", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg6"));
    STRCMP_EQUAL("this is a loooooooooooooooong line 3", (const char *)hashtable_get (hashtable, "args6"));
    snprintf (msg, sizeof (msg),
              "@batch=%s PRIVMSG #channel :this is a loooooooooooooooong line 4", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg7"));
    STRCMP_EQUAL("this is a loooooooooooooooong line 4", (const char *)hashtable_get (hashtable, "args7"));
    snprintf (msg, sizeof (msg),
              "BATCH -%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg8"));
    snprintf (msg, sizeof (msg),
              "-%s", batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "args8"));
    STRCMP_EQUAL("test\n"
                 "this is a loooooooooooooooong line 2",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    STRCMP_EQUAL("this is a loooooooooooooooong line 3\n"
                 "this is a loooooooooooooooong line 4",
                 (const char *)hashtable_get (hashtable, "multiline_args2"));
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /*
     * PRIVMSG with multiline and long lines exceeding "max-lines": each long
     * line is sent in multiple messages, which are counted as lines
     */
    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;
    server->multiline_max_lines = 3;
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    memset (long_line1, 'a', 599);
    long_line1[599] = '\0';
    memset (long_line2, 'b', 599);
    long_line2[599] = '\0';
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :%s\n%s\nshort", long_line1, long_line2);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    /* batch 1: line 1 (2 msgs), batch 2: line 2 (2 msgs) + "short" */
    STRCMP_EQUAL("9", (const char *)hashtable_get (hashtable, "count"));
    check_multiline_batches (hashtable, 3, IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 2);
    STRNCMP_EQUAL("BATCH +", (const char *)hashtable_get (hashtable, "msg1"), 7);
    STRNCMP_EQUAL("BATCH -", (const char *)hashtable_get (hashtable, "msg4"), 7);
    STRNCMP_EQUAL("BATCH +", (const char *)hashtable_get (hashtable, "msg5"), 7);
    STRNCMP_EQUAL("BATCH -", (const char *)hashtable_get (hashtable, "msg9"), 7);
    STRCMP_EQUAL("short", (const char *)hashtable_get (hashtable, "args8"));
    STRCMP_EQUAL(long_line1,
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    snprintf (msg, sizeof (msg), "%s\nshort", long_line2);
    STRCMP_EQUAL(msg,
                 (const char *)hashtable_get (hashtable, "multiline_args2"));
    hashtable_free (hashtable);

    /*
     * PRIVMSG with multiline and a line longer than a whole batch: the line
     * is split in multiple batches
     */
    server->multiline_max_lines = 2;
    memset (long_line1, 'c', 999);
    long_line1[999] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s\nshort", long_line1);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    /* batch 1: 2 msgs of the line, batch 2: last msg of the line + "short" */
    STRCMP_EQUAL("8", (const char *)hashtable_get (hashtable, "count"));
    check_multiline_batches (hashtable, 2, IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 2);
    STRCMP_EQUAL("short", (const char *)hashtable_get (hashtable, "args7"));
    ptr_msg = (const char *)hashtable_get (hashtable, "multiline_args2");
    CHECK(ptr_msg);
    CHECK(strchr (ptr_msg, '\n'));
    STRCMP_EQUAL("short", strchr (ptr_msg, '\n') + 1);
    hashtable_free (hashtable);

    /*
     * PRIVMSG with multiline and bold set in the first line: it is set again
     * in the next lines (after a reset)
     */
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :\x02one\ntwo\nthree");
    CHECK(hashtable);
    STRCMP_EQUAL("7", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("\x02one", (const char *)hashtable_get (hashtable, "args2"));
    STRCMP_EQUAL("\x0F\x02two",
                 (const char *)hashtable_get (hashtable, "args3"));
    STRCMP_EQUAL("\x0F\x02three",
                 (const char *)hashtable_get (hashtable, "args6"));
    STRCMP_EQUAL("\x02one\n\x0F\x02two",
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    STRCMP_EQUAL("\x0F\x02three",
                 (const char *)hashtable_get (hashtable, "multiline_args2"));
    hashtable_free (hashtable);

    /*
     * PRIVMSG with multiline and a long line exceeding "max-bytes" (but not
     * "max-lines"): the line is split in multiple batches
     */
    server->multiline_max_bytes = 1000;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;
    memset (long_line1, 'd', 1299);
    long_line1[1299] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s\nshort", long_line1);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    check_multiline_batches (hashtable, IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                             1000, 2);
    hashtable_free (hashtable);

    /*
     * PRIVMSG with multiline and very small "max-bytes" (smaller than an IRC
     * message): each message fits in a batch
     */
    server->multiline_max_bytes = 200;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;
    long_text = (char *)malloc (4096);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :");
    for (i = 0; i < 90; i++)
        strcat (long_text, "abcd ");
    strcat (long_text, "\nshort");
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    check_multiline_batches (hashtable, IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                             200, 3);
    hashtable_free (hashtable);
    free (long_text);

    /*
     * PRIVMSG with multiline and a line bigger than a batch after a short
     * line: the line fills the current batch (which is not ended before)
     */
    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;
    server->multiline_max_lines = 3;
    long_text = (char *)malloc (4096);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :short\n");
    for (i = 0; i < 300; i++)
        strcat (long_text, "abcd ");
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    /* line of 4 messages: batch 1 = "short" + 2 msgs, batch 2 = 2 msgs */
    check_multiline_batches (hashtable, 3,
                             IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 2);
    STRCMP_EQUAL("short", (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);
    free (long_text);

    /*
     * PRIVMSG with multiline and a long line of words: messages after the
     * first one have tag "draft/multiline-concat", spaces are kept at the
     * end of messages, and the local echo is the line
     */
    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;
    long_text = (char *)malloc (4096);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :");
    for (i = 0; i < 150; i++)
        strcat (long_text, "abcd ");
    strcat (long_text, "end\nshort");
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    /* BATCH +, 2 msgs (line), 1 msg (short), BATCH - */
    STRCMP_EQUAL("5", (const char *)hashtable_get (hashtable, "count"));
    check_multiline_batches (hashtable, IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                             IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 1);
    ptr_msg = (const char *)hashtable_get (hashtable, "msg1");
    CHECK(ptr_msg);
    snprintf (batch_ref, sizeof (batch_ref), "%s", ptr_msg + 7);
    pos1 = strchr (batch_ref, ' ');
    CHECK(pos1);
    batch_ref[pos1 - batch_ref] = '\0';
    snprintf (msg, sizeof (msg), "@batch=%s PRIVMSG #channel :abcd ",
              batch_ref);
    STRNCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg2"),
                  strlen (msg));
    snprintf (msg, sizeof (msg),
              "@batch=%s;draft/multiline-concat PRIVMSG #channel :",
              batch_ref);
    STRNCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg3"),
                  strlen (msg));
    snprintf (msg, sizeof (msg), "@batch=%s PRIVMSG #channel :short",
              batch_ref);
    STRCMP_EQUAL(msg, (const char *)hashtable_get (hashtable, "msg4"));
    ptr_msg = (const char *)hashtable_get (hashtable, "args2");
    CHECK(ptr_msg);
    LONGS_EQUAL(' ', ptr_msg[strlen (ptr_msg) - 1]);
    STRCMP_EQUAL(long_text + 18,
                 (const char *)hashtable_get (hashtable, "multiline_args1"));
    hashtable_free (hashtable);
    free (long_text);

    /*
     * PRIVMSG with multiline and a long run of spaces in a line: no message
     * with tag "draft/multiline-concat" has only spaces
     */
    long_text = (char *)malloc (4096);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :aaaa");
    for (i = 0; i < 120; i++)
        strcat (long_text, "          ");
    strcat (long_text, "bbbb\nshort");
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    check_multiline_batches (hashtable, IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                             IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 1);
    hashtable_free (hashtable);
    free (long_text);

    /*
     * PRIVMSG with multiline and a long line ending with a long run of
     * spaces: no message with tag "draft/multiline-concat" has only spaces
     */
    long_text = (char *)malloc (4096);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :");
    for (i = 0; i < 100; i++)
        strcat (long_text, "abcd ");
    for (i = 0; i < 60; i++)
        strcat (long_text, "          ");
    strcat (long_text, "\nshort");
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    check_multiline_batches (hashtable, IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES,
                             IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 1);
    hashtable_free (hashtable);
    free (long_text);

    /*
     * PRIVMSG with multiline: 10 long paragraphs separated by empty lines,
     * with limits of UnrealIRCd (each batch must have at most 15 lines)
     */
    server->multiline_max_bytes = 5250;
    server->multiline_max_lines = 15;
    long_text = (char *)malloc (16384);
    CHECK(long_text);
    strcpy (long_text, "PRIVMSG #channel :");
    for (i = 0; i < 10; i++)
    {
        if (i > 0)
            strcat (long_text, "\n\n");
        for (j = 0; j < 100; j++)
            strcat (long_text, "lorem ips ");
    }
    hashtable = irc_message_split (server, long_text);
    CHECK(hashtable);
    check_multiline_batches (hashtable, 15, 5250, 3);
    hashtable_free (hashtable);
    free (long_text);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;

    /* PRIVMSG with newlines but no server: BATCH is not used */
    hashtable = irc_message_split (NULL, "PRIVMSG #channel :test\n\nline 3");
    CHECK(hashtable);
    LONGS_EQUAL(7, hashtable->items_count);
    STRCMP_EQUAL("3", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :test",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("test", (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("PRIVMSG #channel :",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("", (const char *)hashtable_get (hashtable, "args2"));
    STRCMP_EQUAL("PRIVMSG #channel :line 3",
                 (const char *)hashtable_get (hashtable, "msg3"));
    STRCMP_EQUAL("line 3", (const char *)hashtable_get (hashtable, "args3"));

    /* 005: no split */
    hashtable = irc_message_split (server, "005 nick " MSG_005);
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("005 nick CHANTYPES=# EXCEPTS INVEX "
                 "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 "
                 "PREFIX=(ov)@+ MAXLIST=bqeI:100 MODES=4 NETWORK=libera "
                 "STATUSMSG=@+ CALLERID=g CASEMAPPING=rfc1459 CHARSET=ascii "
                 "NICKLEN=16 CHANNELLEN=50 TOPICLEN=390 DEAF=D FNC "
                 "TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,PRIVMSG:4,NOTICE:4,"
                 "ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 SAFELIST "
                 "ELIST=CTU CPRIVMSG :are supported by this server",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("CHANTYPES=# EXCEPTS INVEX "
                 "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 "
                 "PREFIX=(ov)@+ MAXLIST=bqeI:100 MODES=4 NETWORK=libera "
                 "STATUSMSG=@+ CALLERID=g CASEMAPPING=rfc1459 CHARSET=ascii "
                 "NICKLEN=16 CHANNELLEN=50 TOPICLEN=390 DEAF=D FNC "
                 "TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,PRIVMSG:4,NOTICE:4,"
                 "ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 SAFELIST "
                 "ELIST=CTU CPRIVMSG",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* long 005: 1 split */
    hashtable = irc_message_split (server, "005 nick " MSG_LONG_005);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("005 nick CHANTYPES=# EXCEPTS INVEX "
                 "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 "
                 "PREFIX=(ov)@+ MAXLIST=bqeI:100 MODES=4 NETWORK=libera "
                 "STATUSMSG=@+ CALLERID=g CASEMAPPING=rfc1459 CHARSET=ascii "
                 "NICKLEN=16 CHANNELLEN=50 TOPICLEN=390 DEAF=D FNC "
                 "TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,PRIVMSG:4,NOTICE:4,"
                 "ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 SAFELIST "
                 "ELIST=CTU CPRIVMSG TEST1:abc TEST2:dev TEST3:ghi TEST4:jkl "
                 "TEST5:mno TEST6:pqr TEST7:stu TEST8:vwx TEST9:yz ABC:1 "
                 ":are supported by this server",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("CHANTYPES=# EXCEPTS INVEX "
                 "CHANMODES=eIbq,k,flj,CFLMPQScgimnprstz CHANLIMIT=#:120 "
                 "PREFIX=(ov)@+ MAXLIST=bqeI:100 MODES=4 NETWORK=libera "
                 "STATUSMSG=@+ CALLERID=g CASEMAPPING=rfc1459 CHARSET=ascii "
                 "NICKLEN=16 CHANNELLEN=50 TOPICLEN=390 DEAF=D FNC "
                 "TARGMAX=NAMES:1,LIST:1,KICK:1,WHOIS:1,PRIVMSG:4,NOTICE:4,"
                 "ACCEPT:,MONITOR: EXTBAN=$,ajrxz CLIENTVER=3.0 SAFELIST "
                 "ELIST=CTU CPRIVMSG TEST1:abc TEST2:dev TEST3:ghi TEST4:jkl "
                 "TEST5:mno TEST6:pqr TEST7:stu TEST8:vwx TEST9:yz ABC:1",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("005 nick DEF:2 GHI:3 JKL:4 MNO:5 PQR:6 STU:7 VWX:8 YT:9 :ar"
                 "e supported by this server",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("DEF:2 GHI:3 JKL:4 MNO:5 PQR:6 STU:7 VWX:8 YT:9",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* 353 with small of content: no split */
    hashtable = irc_message_split (server,
                                   ":irc.example.org 353 mynick = #channel "
                                   ":nick1 nick2");
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL(":irc.example.org 353 mynick = #channel :nick1 nick2",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick1 nick2",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /* 353 with 512 bytes of content: 1 split */
    hashtable = irc_message_split (server,
                                   ":irc.example.org 353 mynick = #channel "
                                   ":" NICKS_512_SPACE);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL(":irc.example.org 353 mynick = #channel :nick01 nick02 nick0"
                 "3 nick04 nick05 nick06 nick07 nick08 nick09 nick10 nick11 n"
                 "ick12 nick13 nick14 nick15 nick16 nick17 nick18 nick19 nick"
                 "20 nick21 nick22 nick23 nick24 nick25 nick26 nick27 nick28 "
                 "nick29 nick30 nick31 nick32 nick33 nick34 nick35 nick36 nic"
                 "k37 nick38 nick39 nick40 nick41 nick42 nick43 nick44 nick45"
                 " nick46 nick47 nick48 nick49 nick50 nick51 nick52 nick53 ni"
                 "ck54 nick55 nick56 nick57 nick58 nick59 nick60 nick61 nick6"
                 "2 nick63 nick64 nick65 nick66 nick67",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick01 nick02 nick03 nick04 nick05 nick06 nick07 nick08 nic"
                 "k09 nick10 nick11 nick12 nick13 nick14 nick15 nick16 nick17"
                 " nick18 nick19 nick20 nick21 nick22 nick23 nick24 nick25 ni"
                 "ck26 nick27 nick28 nick29 nick30 nick31 nick32 nick33 nick3"
                 "4 nick35 nick36 nick37 nick38 nick39 nick40 nick41 nick42 n"
                 "ick43 nick44 nick45 nick46 nick47 nick48 nick49 nick50 nick"
                 "51 nick52 nick53 nick54 nick55 nick56 nick57 nick58 nick59 "
                 "nick60 nick61 nick62 nick63 nick64 nick65 nick66 nick67",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL(":irc.example.org 353 mynick = #channel :nick68 nick69 nick7"
                 "0 nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("nick68 nick69 nick70 nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* 353 with 512 bytes of content but no "=": 1 split */
    hashtable = irc_message_split (server,
                                   ":irc.example.org 353 mynick #channel "
                                   ":" NICKS_512_SPACE);
    CHECK(hashtable);
    LONGS_EQUAL(5, hashtable->items_count);
    STRCMP_EQUAL("2",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL(":irc.example.org 353 mynick #channel :nick01 nick02 nick03 "
                 "nick04 nick05 nick06 nick07 nick08 nick09 nick10 nick11 nic"
                 "k12 nick13 nick14 nick15 nick16 nick17 nick18 nick19 nick20"
                 " nick21 nick22 nick23 nick24 nick25 nick26 nick27 nick28 ni"
                 "ck29 nick30 nick31 nick32 nick33 nick34 nick35 nick36 nick3"
                 "7 nick38 nick39 nick40 nick41 nick42 nick43 nick44 nick45 n"
                 "ick46 nick47 nick48 nick49 nick50 nick51 nick52 nick53 nick"
                 "54 nick55 nick56 nick57 nick58 nick59 nick60 nick61 nick62 "
                 "nick63 nick64 nick65 nick66 nick67",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("nick01 nick02 nick03 nick04 nick05 nick06 nick07 nick08 nic"
                 "k09 nick10 nick11 nick12 nick13 nick14 nick15 nick16 nick17"
                 " nick18 nick19 nick20 nick21 nick22 nick23 nick24 nick25 ni"
                 "ck26 nick27 nick28 nick29 nick30 nick31 nick32 nick33 nick3"
                 "4 nick35 nick36 nick37 nick38 nick39 nick40 nick41 nick42 n"
                 "ick43 nick44 nick45 nick46 nick47 nick48 nick49 nick50 nick"
                 "51 nick52 nick53 nick54 nick55 nick56 nick57 nick58 nick59 "
                 "nick60 nick61 nick62 nick63 nick64 nick65 nick66 nick67",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL(":irc.example.org 353 mynick #channel :nick68 nick69 nick70 "
                 "nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("nick68 nick69 nick70 nick71 nick72 nick__73",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* PRIVMSG with 512 bytes and split_msg_max_length == 0: no split */
    config_file_option_set (
        irc_config_server_default[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH],
        "0", 1);
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :" LOREM_IPSUM_512);
    CHECK(hashtable);
    LONGS_EQUAL(3, hashtable->items_count);
    STRCMP_EQUAL("1",
                 (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #channel :Lorem ipsum dolor sit amet, consectetur a"
                 "dipiscing elit. Fusce auctor ac leo ut maximus. Curabitur v"
                 "estibulum facilisis neque, vitae sodales elit pulvinar ac. "
                 "Mauris suscipit pharetra metus eu hendrerit. Proin viverra "
                 "ligula ut nibh malesuada, vel vehicula leo pulvinar. Nullam"
                 " tellus dolor, posuere sed orci in, pretium fermentum ante."
                 " Donec a quam vulputate, fermentum nisi nec, convallis sapi"
                 "en. Vestibulum malesuada dui eget iaculis sagittis. Praesen"
                 "t egestas non ex quis blandit. Maecenas quis leo nunc. In.",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("Lorem ipsum dolor sit amet, consectetur adipiscing elit. Fu"
                 "sce auctor ac leo ut maximus. Curabitur vestibulum facilisi"
                 "s neque, vitae sodales elit pulvinar ac. Mauris suscipit ph"
                 "aretra metus eu hendrerit. Proin viverra ligula ut nibh mal"
                 "esuada, vel vehicula leo pulvinar. Nullam tellus dolor, pos"
                 "uere sed orci in, pretium fermentum ante. Donec a quam vulp"
                 "utate, fermentum nisi nec, convallis sapien. Vestibulum mal"
                 "esuada dui eget iaculis sagittis. Praesent egestas non ex q"
                 "uis blandit. Maecenas quis leo nunc. In.",
                 (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);

    /*
     * PRIVMSG with multiline, split_msg_max_length == 0 and a line bigger
     * than "max-bytes": the line is not split
     */
    server->multiline_max_bytes = 200;
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    hashtable = irc_message_split (server,
                                   "PRIVMSG #channel :" LOREM_IPSUM_512
                                   "\nshort");
    CHECK(hashtable);
    /* batch 1: long line (not split), batch 2: "short" */
    STRCMP_EQUAL("6", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("short", (const char *)hashtable_get (hashtable, "args5"));
    STRNCMP_EQUAL("Lorem ipsum dolor sit amet",
                  (const char *)hashtable_get (hashtable, "args2"), 26);
    STRNCMP_EQUAL("Maecenas quis leo nunc. In.",
                  (const char *)hashtable_get (hashtable, "args2")
                  + strlen ((const char *)hashtable_get (hashtable, "args2")) - 27,
                  27);
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");
    server->multiline_max_bytes = IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES;

    config_file_option_unset (
        irc_config_server_default[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH]);

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_message_split (with codes as long as the max length of a part)
 */

TEST(IrcMessage, SplitCodesLongerThanMaxLength)
{
    struct t_irc_server *server;
    struct t_hashtable *hashtable;
    const char *codes = "\x02\x1D\x1F\x16\x1E\x11\x04" "AABBCC,DDEEFF";
    const char *ptr_args;
    char msg[1024], expected[1024], text[64];
    int i, found;

    server = irc_server_alloc ("test_split_codes_max_length");
    CHECK(server);

    /* The max length of a part is 20 bytes. */
    server->msg_max_length = 128;
    memset (text, 'x', 44);
    text[44] = '\0';

    /*
     * Codes longer than the max length, replaced by the codes of the
     * formatting at their end (here only the last color), followed by text.
     */
    msg[0] = '\0';
    strcat (msg, "PRIVMSG #ab :");
    for (i = 0; i < 10; i++)
    {
        strcat (msg, "\x03" "04");
    }
    strcat (msg, text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("PRIVMSG #ab :\x03" "04xxxxxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg1"));
    hashtable_free (hashtable);

    /*
     * Same with a space after the codes: the space is skipped (the text after
     * it does not fit in the message).
     */
    msg[0] = '\0';
    strcat (msg, "PRIVMSG #ab :");
    for (i = 0; i < 10; i++)
    {
        strcat (msg, "\x03" "04");
    }
    strcat (msg, " ");
    strcat (msg, text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("PRIVMSG #ab :\x03" "04xxxxxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #ab :\x03" "04xxxxxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg2"));
    hashtable_free (hashtable);

    /*
     * Codes of formatting as long as the max length: no text fits after
     * them, so they are replaced by the codes that fit with text (only the
     * attributes); they are too long to be added in the next messages (the
     * max length is honored, no message with only the codes).
     */
    snprintf (msg, sizeof (msg), "PRIVMSG #ab :%s%s", codes, text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("3", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #ab :\x02\x16\x1D\x1E\x1F\x11" "xxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg1"));
    STRCMP_EQUAL("PRIVMSG #ab :xxxxxxxxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg2"));
    STRCMP_EQUAL("PRIVMSG #ab :xxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg3"));
    hashtable_free (hashtable);

    /*
     * Nothing fits after the codes sent again (max length of 4 bytes): the
     * codes are not sent.
     */
    server->msg_max_length = 112;
    hashtable = irc_message_split (server,
                                   "PRIVMSG #ab :\x02" "aaa"
                                   "\xf0\x9f\x98\x80");
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("\x02" "aaa", (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("\xf0\x9f\x98\x80",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /*
     * Code longer than the max length (5 bytes): the code is not sent (a
     * code is never cut).
     */
    server->msg_max_length = 113;
    hashtable = irc_message_split (server,
                                   "PRIVMSG #ab :\x04" "AABBCC,112233xyz");
    CHECK(hashtable);
    STRCMP_EQUAL("1", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("xyz", (const char *)hashtable_get (hashtable, "args1"));
    hashtable_free (hashtable);
    server->msg_max_length = 128;

    /*
     * Multiline batch: the codes replaced start with "^O" (they change the
     * formatting of the previous part if the parts are joined).
     */
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    msg[0] = '\0';
    strcat (msg, "PRIVMSG #ab :x\n\x02" "aaaaaaaaaaaaaaaaa ");
    for (i = 0; i < 30; i++)
    {
        strcat (msg, "\x0F");
    }
    strcat (msg, "bbbb");
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    found = 0;
    for (i = 1; i < 10; i++)
    {
        snprintf (expected, sizeof (expected), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, expected);
        if (ptr_args && (strcmp (ptr_args, "\x0F" "bbbb") == 0))
            found = 1;
    }
    LONGS_EQUAL(1, found);
    hashtable_free (hashtable);
    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    /* Codes at the end without text after them: not sent. */
    snprintf (msg, sizeof (msg),
              "PRIVMSG #ab :\x02" "xxxxxxxxxxxxxxxxxxx" "\x0F\x03" "04");
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("1", (const char *)hashtable_get (hashtable, "count"));
    STRCMP_EQUAL("PRIVMSG #ab :\x02" "xxxxxxxxxxxxxxxxxxx",
                 (const char *)hashtable_get (hashtable, "msg1"));
    hashtable_free (hashtable);

    irc_server_free (server);
}


/*
 * Test functions:
 *   irc_message_split (PRIVMSG with IRC formatting codes)
 */

TEST(IrcMessage, SplitColors)
{
    struct t_irc_server *server;
    struct t_hashtable *hashtable;
    const char *args1, *args2, *ptr_args;
    char text[4096], msg[8192], key[32];
    struct t_irc_color_formatting formatting;
    int i, length, length_first, count;

    server = irc_server_alloc ("test_split_colors");
    CHECK(server);

    /* Length of the first part of a long message without codes. */
    memset (text, 'a', 1000);
    text[1000] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    args1 = (const char *)hashtable_get (hashtable, "args1");
    CHECK(args1);
    length = strlen (args1);
    CHECK(length > 100);
    length_first = length;
    hashtable_free (hashtable);

    /* Bold and text color are sent again at the beginning of next part. */
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02\x03" "04%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    CHECK(atoi ((const char *)hashtable_get (hashtable, "count")) >= 2);
    args2 = (const char *)hashtable_get (hashtable, "args2");
    CHECK(args2);
    STRNCMP_EQUAL("\x02\x03" "04aaa", args2, 6);
    STRNCMP_EQUAL("PRIVMSG #channel :\x02\x03" "04aaa",
                  (const char *)hashtable_get (hashtable, "msg2"), 24);
    hashtable_free (hashtable);

    /* Hex colors (text and background) are sent again too. */
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :\x04" "FF7F00,000080%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    args2 = (const char *)hashtable_get (hashtable, "args2");
    CHECK(args2);
    STRNCMP_EQUAL("\x04" "FF7F00,000080aaa", args2, 17);
    hashtable_free (hashtable);

    /* A color code at the split position is not split. */
    memset (text, 'a', length - 3);
    snprintf (text + length - 3, sizeof (text) - length + 3,
              "\x03" "12,05bbbbbbbbbb");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    args1 = (const char *)hashtable_get (hashtable, "args1");
    LONGS_EQUAL(length - 3, strlen (args1));
    STRCMP_EQUAL("\x03" "12,05bbbbbbbbbb",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* Invalid UTF-8 byte before a color code: the code is not split. */
    memset (text, 'a', length - 4);
    snprintf (text + length - 4, sizeof (text) - length + 4, "%s",
              "\xE9" "\x03" "04,05bbbbbbbbbb");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    args1 = (const char *)hashtable_get (hashtable, "args1");
    LONGS_EQUAL(length - 3, strlen (args1));
    STRCMP_EQUAL("\x03" "04,05bbbbbbbbbb",
                 (const char *)hashtable_get (hashtable, "args2"));
    hashtable_free (hashtable);

    /* Many color codes: each part has only complete codes. */
    text[0] = '\0';
    for (i = 0; i < 300; i++)
        strcat (text, "\x03" "04,02a");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 4);
    for (i = 1; i <= count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        CHECK(ptr_args);
        /* Parts after the first one start with the current colors. */
        if (i > 1)
        {
            STRNCMP_EQUAL("\x03" "04,02", ptr_args, 6);
            ptr_args += 6;
        }
        LONGS_EQUAL(0, strlen (ptr_args) % 7);
        while (ptr_args[0])
        {
            STRNCMP_EQUAL("\x03" "04,02a", ptr_args, 7);
            ptr_args += 7;
        }
    }
    hashtable_free (hashtable);

    /*
     * Small max length: codes of formatting are reduced to the attributes
     * or removed, and no message is longer than the max length.
     */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], "128", 1);
    memset (text, 'a', 200);
    text[200] = '\0';
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :\x02\x1D\x1F\x16\x1E\x11\x04"
              "AABBCC,DDEEFF%s",
              text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 2);
    length = 0;
    for (i = 1; i <= count; i++)
    {
        snprintf (key, sizeof (key), "msg%d", i);
        CHECK(strlen ((const char *)hashtable_get (hashtable, key)) <= 128);
        snprintf (key, sizeof (key), "args%d", i);
        for (ptr_args = (const char *)hashtable_get (hashtable, key);
             ptr_args[0]; ptr_args++)
        {
            if (ptr_args[0] == 'a')
                length++;
        }
    }
    LONGS_EQUAL(200, length);
    hashtable_free (hashtable);
    config_file_option_reset (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], 1);

    /*
     * Codes too long for a small max length: only the attributes are sent
     * again (they are toggled by the next codes, so they must be kept).
     */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], "180", 1);
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :"
              "\x02\x1D\x1F\x16\x1E\x11\x04" "AABBCC,DDEEFF%s",
              text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 2);
    for (i = 2; i <= count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        STRNCMP_EQUAL("\x02\x16\x1D\x1E\x1F\x11" "a", ptr_args, 7);
    }
    hashtable_free (hashtable);
    config_file_option_reset (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], 1);

    /*
     * Delimiter at the beginning of a part: no empty part, and no message
     * with only codes.
     */
    memset (text, 'a', 399);
    text[399] = '\0';
    memset (text + 600, 'b', 450);
    text[1050] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02%s  %s",
              text, text + 600);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 2);
    for (i = 1; i <= count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        CHECK(ptr_args);
        CHECK(ptr_args[0]);
        CHECK(strcmp (ptr_args, "\x02") != 0);
    }
    hashtable_free (hashtable);

    /*
     * Text which fills the first message, then a reset and a space: they are
     * not sent, but a space displayed with a background is.
     */
    memset (text, 'a', length_first - 3);
    snprintf (text + length_first - 3, sizeof (text) - length_first + 3,
              "\x0F ");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x03" "04%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("1", (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);
    snprintf (text + length_first - 3, sizeof (text) - length_first + 3,
              "\x03" "04,02 ");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x03" "04%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    hashtable_free (hashtable);

    /* Same with spaces in the text: it is not split on the last space. */
    memset (text, 'a', length_first - 1);
    text[length_first - 6] = ' ';
    snprintf (text + length_first - 1, sizeof (text) - length_first + 1,
              "\x0F");
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("1", (const char *)hashtable_get (hashtable, "count"));
    LONGS_EQUAL(length_first,
                strlen ((const char *)hashtable_get (hashtable, "args1")));
    hashtable_free (hashtable);

    /* Very long run of spaces after some text (it must not be slow). */
    {
        std::string str_long = "PRIVMSG #channel :\x02x";
        str_long += std::string (100000, ' ') + "y";
        hashtable = irc_message_split (server, str_long.c_str ());
        CHECK(hashtable);
        STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
        hashtable_free (hashtable);
    }

    /*
     * Space displayed with a background, then a word longer than the max
     * length: the space is not sent alone; a word that fits is not split.
     */
    memset (text, 'a', 600);
    text[600] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x03" "00,02 %s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    STRNCMP_EQUAL("\x03" "00,02 aaa",
                  (const char *)hashtable_get (hashtable, "args1"), 10);
    hashtable_free (hashtable);
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :\x03" "00,02 \x0F %s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    STRNCMP_EQUAL("\x03" "00,02 \x0F aaa",
                  (const char *)hashtable_get (hashtable, "args1"), 12);
    hashtable_free (hashtable);
    memset (text, ' ', 200);
    text[500] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x03" "00,02%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    STRCMP_EQUAL("2", (const char *)hashtable_get (hashtable, "count"));
    LONGS_EQUAL(6 + 200,
                strlen ((const char *)hashtable_get (hashtable, "args1")));
    LONGS_EQUAL(6 + 300,
                strlen ((const char *)hashtable_get (hashtable, "args2")));
    hashtable_free (hashtable);

    /*
     * Multiline batch: the lines may be joined by IRC clients, so the codes
     * sent again start with "^O" (reset).
     */
    hashtable_set (server->cap_list, "batch", NULL);
    hashtable_set (server->cap_list, "draft/multiline", NULL);
    memset (text, 'a', 1000);
    text[1000] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02%s\nline2", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 4);
    ptr_args = (const char *)hashtable_get (hashtable, "args2");
    CHECK(ptr_args);
    STRNCMP_EQUAL("\x02" "aaa", ptr_args, 4);
    ptr_args = (const char *)hashtable_get (hashtable, "args3");
    CHECK(ptr_args);
    STRNCMP_EQUAL("\x0F\x02" "aaa", ptr_args, 5);
    hashtable_free (hashtable);

    /*
     * Multiline batch full before a line bigger than a batch: the line starts
     * a new batch, with the formatting of the previous lines.
     */
    server->multiline_max_lines = 2;
    memset (text, 'c', 1100);
    text[20] = '\x02';
    text[1100] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02one\ntwo\n%s", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    /* batch 1: "one" + "two", batches 2 and 3: long line (3 messages) */
    check_multiline_batches (hashtable, 2,
                             IRC_SERVER_MULTILINE_DEFAULT_MAX_BYTES, 3);
    ptr_args = NULL;
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    for (i = 1; i <= count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        if (ptr_args && strstr (ptr_args, "cccc"))
            break;
    }
    CHECK(ptr_args);
    STRNCMP_EQUAL("\x0F\x02" "cccccccccccccccccccc" "\x02" "ccc",
                  ptr_args, 26);
    hashtable_free (hashtable);
    server->multiline_max_lines = IRC_SERVER_MULTILINE_DEFAULT_MAX_LINES;

    /*
     * Multiline batch with a small max length: colors are sent again with the
     * attributes, after the reset.
     */
    config_file_option_set (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], "160", 1);
    memset (text, 'a', 200);
    text[200] = '\0';
    snprintf (msg, sizeof (msg),
              "PRIVMSG #channel :\x02\x04" "AABBCC,DDEEFF%s\nline2", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    CHECK(count >= 5);
    for (i = 3; i < count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        CHECK(ptr_args);
        STRNCMP_EQUAL("\x0F\x02\x04" "AABBCC,DDEEFF", ptr_args, 16);
    }
    hashtable_free (hashtable);
    config_file_option_reset (
        server->options[IRC_SERVER_OPTION_SPLIT_MSG_MAX_LENGTH], 1);

    /*
     * Multiline batch: reset in delimiters skipped at the end of a line, it
     * is sent, so that the next line is not in bold.
     */
    memset (text, 'a', 395);
    memset (text + 395, ' ', 530);
    text[395 + 30] = '\x0F';
    text[395 + 530] = '\0';
    snprintf (msg, sizeof (msg), "PRIVMSG #channel :\x02%s\nline2", text);
    hashtable = irc_message_split (server, msg);
    CHECK(hashtable);
    irc_color_formatting_init (&formatting);
    count = atoi ((const char *)hashtable_get (hashtable, "count"));
    for (i = 1; i <= count; i++)
    {
        snprintf (key, sizeof (key), "args%d", i);
        ptr_args = (const char *)hashtable_get (hashtable, key);
        CHECK(ptr_args);
        if (strcmp (ptr_args, "line2") == 0)
            break;
        snprintf (key, sizeof (key), "msg%d", i);
        if (strstr ((const char *)hashtable_get (hashtable, key), "PRIVMSG"))
            irc_color_formatting_update (&formatting, ptr_args,
                                         strlen (ptr_args));
    }
    CHECK(i <= count);
    LONGS_EQUAL(0, formatting.bold);
    hashtable_free (hashtable);

    hashtable_remove (server->cap_list, "batch");
    hashtable_remove (server->cap_list, "draft/multiline");

    irc_server_free (server);
}

/*
 * Test functions:
 *   irc_message_split_skip_codes
 */

TEST(IrcMessage, SplitSkipCodes)
{
    const char *string;

    /* without formatting: codes are text */
    string = "\x02\x03" "04abc";
    POINTERS_EQUAL(string,
                   irc_message_split_skip_codes (string,
                                                 IRC_MESSAGE_SPLIT_PLAIN));

    string = "abc";
    POINTERS_EQUAL(string,
                   irc_message_split_skip_codes (string,
                                                 IRC_MESSAGE_SPLIT_CODES));
    string = "\x02\x03" "04,05abc";
    POINTERS_EQUAL(string + 7,
                   irc_message_split_skip_codes (string,
                                                 IRC_MESSAGE_SPLIT_CODES));
    string = " \x02" "abc";
    POINTERS_EQUAL(string,
                   irc_message_split_skip_codes (string,
                                                 IRC_MESSAGE_SPLIT_CODES));
    /* only codes: end of string */
    string = "\x02\x1F";
    POINTERS_EQUAL(string + 2,
                   irc_message_split_skip_codes (string,
                                                 IRC_MESSAGE_SPLIT_CODES));
}

/*
 * Test functions:
 *   irc_message_split_scan
 */

TEST(IrcMessage, SplitScan)
{
    struct t_irc_message_split_scan scan;
    struct t_irc_color_formatting formatting;
    const char *string;

    irc_color_formatting_init (&formatting);

    /* without formatting: everything fits */
    string = "abc def";
    irc_message_split_scan (&scan, string, ' ', 0, 16,
                            IRC_MESSAGE_SPLIT_PLAIN, &formatting);
    POINTERS_EQUAL(string + 7, scan.pos);
    POINTERS_EQUAL(string + 3, scan.pos_last_delim);
    POINTERS_EQUAL(string, scan.pos_first_text);
    POINTERS_EQUAL(string + 6, scan.pos_last_text);
    LONGS_EQUAL(0, scan.last_delim_displayed);

    /* delimiter that does not fit: split allowed if it is not kept */
    irc_message_split_scan (&scan, string, ' ', 0, 3,
                            IRC_MESSAGE_SPLIT_PLAIN, &formatting);
    POINTERS_EQUAL(string + 3, scan.pos);
    POINTERS_EQUAL(string + 3, scan.pos_last_delim);
    POINTERS_EQUAL(string + 2, scan.pos_last_text);
    irc_message_split_scan (&scan, string, ' ', 1, 3,
                            IRC_MESSAGE_SPLIT_PLAIN, &formatting);
    POINTERS_EQUAL(string + 3, scan.pos);
    POINTERS_EQUAL(NULL, scan.pos_last_delim);

    /* a code is not text and is never cut */
    string = "\x03" "04,05abc";
    irc_message_split_scan (&scan, string, ' ', 0, 4,
                            IRC_MESSAGE_SPLIT_CODES, &formatting);
    POINTERS_EQUAL(string, scan.pos);
    POINTERS_EQUAL(NULL, scan.pos_first_text);
    POINTERS_EQUAL(NULL, scan.pos_last_text);
    irc_message_split_scan (&scan, string, ' ', 0, 7,
                            IRC_MESSAGE_SPLIT_CODES, &formatting);
    POINTERS_EQUAL(string + 7, scan.pos);
    POINTERS_EQUAL(string + 6, scan.pos_first_text);
    POINTERS_EQUAL(string + 6, scan.pos_last_text);

    /* delimiter displayed with a background color: it is text */
    string = "\x03" "04,05 abc def";
    irc_message_split_scan (&scan, string, ' ', 0, 16,
                            IRC_MESSAGE_SPLIT_CODES, &formatting);
    POINTERS_EQUAL(string + 14, scan.pos);
    POINTERS_EQUAL(string + 10, scan.pos_last_delim);
    POINTERS_EQUAL(string + 6, scan.pos_first_text);
    POINTERS_EQUAL(string + 7, scan.pos_first_word);
    POINTERS_EQUAL(string + 13, scan.pos_last_text);
    LONGS_EQUAL(1, scan.last_delim_displayed);
    /* the formatting given is not changed */
    LONGS_EQUAL(IRC_COLOR_FORMATTING_NONE, formatting.bg);

    /* formatting at the beginning of arguments: delimiter displayed */
    irc_color_formatting_update (&formatting, "\x1F", 1);
    string = "abc def";
    irc_message_split_scan (&scan, string, ' ', 0, 16,
                            IRC_MESSAGE_SPLIT_CODES, &formatting);
    POINTERS_EQUAL(string + 3, scan.pos_last_delim);
    LONGS_EQUAL(1, scan.last_delim_displayed);
}

/*
 * Test functions:
 *   irc_message_split_string (with IRC codes in arguments)
 */

TEST(IrcMessage, SplitStringColors)
{
    struct t_irc_message_split_context context;
    struct t_irc_color_formatting formatting;
    struct t_hashtable *hashtable;
    int messages;

    context.hashtable = hashtable_new (32,
                                       WEECHAT_HASHTABLE_STRING,
                                       WEECHAT_HASHTABLE_STRING,
                                       NULL, NULL);
    CHECK(context.hashtable);

    /* The max length of arguments is 20 bytes (34 - 14). */

    /* Spaces with a background color are text: they are all kept. */
    context.number = 1;
    context.formatting = NULL;
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x03" "04,05 \x03" "04,06 \x03" "04,07 \x03" "04,08 "
                    "\x03" "04,09 \x03" "04,10 ",
                    "", ' ', 0, -1, 34, IRC_MESSAGE_SPLIT_CODES));
    LONGS_EQUAL(4, context.number);
    STRCMP_EQUAL("\x03" "04,05 \x03" "04,06 ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("\x03" "04,07 \x03" "04,08 ",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    STRCMP_EQUAL("\x03" "04,09 \x03" "04,10 ",
                 (const char *)hashtable_get (context.hashtable, "args3"));

    /* Underlined space: the split is made after it. */
    context.number = 1;
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x1F" "aaaa bbbb cccc dddd eeee",
                    "", ' ', 0, -1, 34, IRC_MESSAGE_SPLIT_CODES));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("\x1F" "aaaa bbbb cccc ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("\x1F" "dddd eeee",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /*
     * Codes longer than the max length: they are replaced by the codes of
     * the formatting at their end, which fit with the text.
     */
    context.number = 1;
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x03" "4,5\x03" "4,5\x03" "4,5\x03" "4,5\x03" "4,5"
                    "\x03" "4,5\x03" "4,5\x03" "4,5\x03" "4,5\x03" "4,5Abc",
                    "", ' ', 0, -1, 34, IRC_MESSAGE_SPLIT_CODES));
    LONGS_EQUAL(2, context.number);
    STRCMP_EQUAL("\x03" "04,05Abc",
                 (const char *)hashtable_get (context.hashtable, "args1"));

    /*
     * Text color set after a default background: the background is not sent
     * again.
     */
    context.number = 1;
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x03" "04,99red \x03" "01black text that is long enough",
                    "", ' ', 0, -1, 34, IRC_MESSAGE_SPLIT_CODES));
    LONGS_EQUAL(4, context.number);
    STRCMP_EQUAL("\x03" "04,99red \x03" "01black",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("\x03" "01text that is long",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    STRCMP_EQUAL("\x03" "01enough",
                 (const char *)hashtable_get (context.hashtable, "args3"));

    /*
     * Messages that may be joined (formatting 2), with bold set by a previous
     * line: it is set again after a reset in each message, and the formatting
     * at the end of the line is stored in the context.
     */
    context.number = 1;
    irc_color_formatting_init (&formatting);
    formatting.bold = 1;
    context.formatting = &formatting;
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x1F" "word0 word1 word2 word3 word4",
                    "", ' ', 1, -1, 34, IRC_MESSAGE_SPLIT_CODES_MULTILINE));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("\x0F\x02\x1F" "word0 word1 ",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("\x0F\x02\x1F" "word2 word3 word4",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    LONGS_EQUAL(1, formatting.bold);
    LONGS_EQUAL(1, formatting.underline);

    /*
     * Code at the end of the line which does not fit in the last message: it
     * is sent with the last char (it changes the formatting of next lines).
     */
    context.number = 1;
    irc_color_formatting_init (&formatting);
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "\x02" "aaaaaaaaaaaaaaaaaaa\x02",
                    "", ' ', 1, -1, 34, IRC_MESSAGE_SPLIT_CODES_MULTILINE));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("\x02" "aaaaaaaaaaaaaaaaaa",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("\x0F\x02" "a\x02",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    LONGS_EQUAL(0, formatting.bold);

    /* Code in trailing spaces: they are sent. */
    context.number = 1;
    irc_color_formatting_init (&formatting);
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "aaaaaaaaaaaaaaaaaaaa  \x02 ",
                    "", ' ', 1, -1, 34, IRC_MESSAGE_SPLIT_CODES_MULTILINE));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaa",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("  \x02 ",
                 (const char *)hashtable_get (context.hashtable, "args2"));
    LONGS_EQUAL(1, formatting.bold);

    /* Spaces skipped without codes: no reset is added. */
    context.number = 1;
    irc_color_formatting_init (&formatting);
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "aaaaaaaaaaaaaaaaaaaa                         bbbb",
                    "", ' ', 1, -1, 34, IRC_MESSAGE_SPLIT_CODES_MULTILINE));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaa",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL("      bbbb",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    /*
     * A space and codes longer than the max length: the codes are skipped,
     * the space is kept before the reset.
     */
    context.number = 1;
    irc_color_formatting_init (&formatting);
    LONGS_EQUAL(1, irc_message_split_string (
                    &context, NULL, NULL, "PRIVMSG", "#c", ":",
                    "aaaaaaaaaaaaaaaaaaaa "
                    "\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F"
                    "\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F\x0F"
                    "bbbb",
                    "", ' ', 1, -1, 34, IRC_MESSAGE_SPLIT_CODES_MULTILINE));
    LONGS_EQUAL(3, context.number);
    STRCMP_EQUAL("aaaaaaaaaaaaaaaaaaaa",
                 (const char *)hashtable_get (context.hashtable, "args1"));
    STRCMP_EQUAL(" \x0F" "bbbb",
                 (const char *)hashtable_get (context.hashtable, "args2"));

    hashtable_free (context.hashtable);

    /* Line of a multiline message, with the formatting of previous lines. */
    irc_color_formatting_init (&formatting);
    formatting.bold = 1;
    hashtable = irc_message_split_batch_line (
        NULL, "PRIVMSG", "#c", "\x1F" "word0 word1 word2 word3 word4", -1, 34,
        4096, &formatting, &messages);
    CHECK(hashtable);
    LONGS_EQUAL(2, messages);
    STRCMP_EQUAL("\x0F\x02\x1F" "word0 word1 ",
                 (const char *)hashtable_get (hashtable, "args1"));
    STRCMP_EQUAL("\x0F\x02\x1F" "word2 word3 word4",
                 (const char *)hashtable_get (hashtable, "args2"));
    LONGS_EQUAL(1, formatting.underline);
    hashtable_free (hashtable);
}
