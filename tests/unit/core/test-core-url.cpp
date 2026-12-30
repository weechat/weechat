/*
 * SPDX-FileCopyrightText: 2014-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test URL functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>
#include "src/core/core-hashtable.h"
#include "src/core/core-string.h"
#include "src/core/core-url.h"
#include "src/plugins/weechat-plugin.h"

extern struct t_url_constant url_proxy_types[];
extern struct t_url_constant url_protocols[];
extern int weeurl_search_constant (struct t_url_constant *constants,
                                   const char *name);
extern int weeurl_search_option (const char *name);
extern size_t weeurl_write_string (void *buffer, size_t size, size_t nmemb,
                                   void *string);
extern void weeurl_option_map_cb (void *data,
                                  struct t_hashtable *hashtable,
                                  const void *key, const void *value);
}

TEST_GROUP(CoreUrl)
{
};

/*
 * Test functions:
 *   weeurl_search_constant
 */

TEST(CoreUrl, SearchConstant)
{
    LONGS_EQUAL(-1, weeurl_search_constant (NULL, NULL));
    LONGS_EQUAL(-1, weeurl_search_constant (NULL, ""));
    LONGS_EQUAL(-1, weeurl_search_constant (NULL, "test"));
    LONGS_EQUAL(-1, weeurl_search_constant (url_proxy_types, NULL));
    LONGS_EQUAL(-1, weeurl_search_constant (url_proxy_types, ""));
    LONGS_EQUAL(-1, weeurl_search_constant (url_proxy_types, "does_not_exist"));

    CHECK(weeurl_search_constant (url_proxy_types, "socks4") >= 0);
    CHECK(weeurl_search_constant (url_proxy_types, "SOCKS4") >= 0);

    CHECK(weeurl_search_constant (url_protocols, "https") >= 0);
    CHECK(weeurl_search_constant (url_protocols, "HTTPS") >= 0);
}

/*
 * Test functions:
 *   weeurl_get_mask_value
 */

TEST(CoreUrl, GetMaskValue)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   weeurl_search_option
 */

TEST(CoreUrl, SearchOption)
{
    LONGS_EQUAL(-1, weeurl_search_option (NULL));
    LONGS_EQUAL(-1, weeurl_search_option (""));
    LONGS_EQUAL(-1, weeurl_search_option ("does_not_exist"));

    /* string */
    CHECK(weeurl_search_option ("interface") >= 0);
    CHECK(weeurl_search_option ("INTERFACE") >= 0);

    /* long */
    CHECK(weeurl_search_option ("proxyport") >= 0);
    CHECK(weeurl_search_option ("PROXYPORT") >= 0);

    /* long long */
    CHECK(weeurl_search_option ("resume_from_large") >= 0);
    CHECK(weeurl_search_option ("RESUME_FROM_LARGE") >= 0);

    /* list */
    CHECK(weeurl_search_option ("httpheader") >= 0);
    CHECK(weeurl_search_option ("HTTPHEADER") >= 0);

    /* mask */
    CHECK(weeurl_search_option ("httpauth") >= 0);
    CHECK(weeurl_search_option ("HTTPAUTH") >= 0);
}

/*
 * Test functions:
 *   weeurl_read
 */

TEST(CoreUrl, Read)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   weeurl_write
 */

TEST(CoreUrl, Write)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   weeurl_write_string
 */

TEST(CoreUrl, WriteString)
{
    char **string, buffer[8];

    string = string_dyn_alloc (64);
    CHECK(string);

    strcpy (buffer, "abc");

    /* No string */
    LONGS_EQUAL(0, weeurl_write_string (buffer, 1, 3, NULL));

    LONGS_EQUAL(0, weeurl_write_string (buffer, 1, 0, string));
    STRCMP_EQUAL("", *string);
    LONGS_EQUAL(3, weeurl_write_string (buffer, 1, 3, string));
    STRCMP_EQUAL("abc", *string);
    LONGS_EQUAL(2, weeurl_write_string (buffer, 1, 2, string));
    STRCMP_EQUAL("abcab", *string);

    /*
     * String would be too long: nothing is added (the size given is greater
     * than the size of buffer, but the buffer is not read).
     */
    LONGS_EQUAL(0, weeurl_write_string (buffer, 1,
                                        URL_MAX_SIZE_STRING - 5 + 1, string));
    STRCMP_EQUAL("abcab", *string);
    LONGS_EQUAL(0, weeurl_write_string (buffer, 1,
                                        URL_MAX_SIZE_STRING + 1, string));
    STRCMP_EQUAL("abcab", *string);

    /* Max size is allowed (only 3 bytes are added, because of the final NUL). */
    LONGS_EQUAL(URL_MAX_SIZE_STRING - 5,
                weeurl_write_string (buffer, 1,
                                     URL_MAX_SIZE_STRING - 5, string));
    STRCMP_EQUAL("abcababc", *string);

    string_dyn_free (string, 1);
}

/*
 * Set an option in a Curl handle with function weeurl_option_map_cb, then
 * download a URL; the download starts at offset 7, unless the option changes
 * this offset.
 *
 * Return the output, NULL if error.
 *
 * Note: result must be freed after use.
 */

char *
test_url_download_with_option (const char *url, const char *option,
                               const char *value)
{
    CURL *curl;
    char **output;
    int rc;

    curl = curl_easy_init ();
    if (!curl)
        return NULL;

    output = string_dyn_alloc (64);
    curl_easy_setopt (curl, CURLOPT_URL, url);
    curl_easy_setopt (curl, CURLOPT_WRITEFUNCTION, &weeurl_write_string);
    curl_easy_setopt (curl, CURLOPT_WRITEDATA, output);
    curl_easy_setopt (curl, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)7);

    weeurl_option_map_cb (curl, NULL, option, value);

    rc = curl_easy_perform (curl);
    curl_easy_cleanup (curl);

    return string_dyn_free (output, (rc == CURLE_OK) ? 0 : 1);
}

/*
 * Test functions:
 *   weeurl_option_map_cb
 */

TEST(CoreUrl, OptionMapCb)
{
    /* Option, value, expected output. */
    const char *options[][3] = {
        { "resume_from", "3", "3456789" },
        { "resume_from", "0", "0123456789" },
        { "resume_from_large", "5", "56789" },
        { "resume_from_large", "0", "0123456789" },
        /* Missing value or not a number: option ignored. */
        { "resume_from", NULL, "789" },
        { "resume_from", "", "789" },
        { "resume_from", "abc", "789" },
        { "resume_from_large", NULL, "789" },
        { "resume_from_large", "", "789" },
        { "resume_from_large", "abc", "789" },
        /* Unknown option: ignored. */
        { "unknown", "1", "789" },
        { NULL, NULL, NULL },
    };
    char *path, *real_path, *url, *output;
    FILE *file;
    int i;

    /* No Curl handle: ignored. */
    weeurl_option_map_cb (NULL, NULL, "resume_from", "1");

    path = string_eval_path_home ("${weechat_data_dir}/test_url_option.txt",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs ("0123456789", file);
    fclose (file);
    /* A "file://" URL needs an absolute path. */
    real_path = realpath (path, NULL);
    CHECK(real_path);
    string_asprintf (&url, "file://%s", real_path);
    CHECK(url);

    for (i = 0; options[i][0]; i++)
    {
        output = test_url_download_with_option (url, options[i][0],
                                                options[i][1]);
        STRCMP_EQUAL(options[i][2], output);
        free (output);
    }

    unlink (path);
    free (url);
    free (real_path);
    free (path);
}

/*
 * Test functions:
 *   weeurl_set_proxy
 */

TEST(CoreUrl, SetProxy)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   weeurl_download
 */

TEST(CoreUrl, Download)
{
    struct t_hashtable *output;
    char *path, *real_path, *url;
    FILE *file;

    output = hashtable_new (32, WEECHAT_HASHTABLE_STRING,
                            WEECHAT_HASHTABLE_STRING, NULL, NULL);
    CHECK(output);

    /* Invalid URL */
    LONGS_EQUAL(1, weeurl_download (NULL, NULL, 0, output, NULL));
    STRCMP_EQUAL("invalid URL", (const char *)hashtable_get (output, "error"));
    hashtable_remove_all (output);
    LONGS_EQUAL(1, weeurl_download ("", NULL, 0, output, NULL));
    hashtable_remove_all (output);

    /* Local file */
    path = string_eval_path_home ("${weechat_data_dir}/test_url_download.txt",
                                  NULL, NULL, NULL);
    CHECK(path);
    file = fopen (path, "w");
    CHECK(file);
    fputs ("test file content\n", file);
    fclose (file);
    /* A "file://" URL needs an absolute path. */
    real_path = realpath (path, NULL);
    CHECK(real_path);
    string_asprintf (&url, "file://%s", real_path);
    CHECK(url);
    LONGS_EQUAL(0, weeurl_download (url, NULL, 10000, output, NULL));
    STRCMP_EQUAL("0", (const char *)hashtable_get (output, "response_code"));
    STRCMP_EQUAL("test file content\n",
                 (const char *)hashtable_get (output, "output"));
    POINTERS_EQUAL(NULL, hashtable_get (output, "error"));
    POINTERS_EQUAL(NULL, hashtable_get (output, "error_code_curl"));
    hashtable_remove_all (output);
    free (url);
    unlink (path);

    /* Missing file: curl error */
    string_asprintf (&url, "file://%s", real_path);
    CHECK(url);
    LONGS_EQUAL(2, weeurl_download (url, NULL, 10000, output, NULL));
    CHECK(hashtable_get (output, "error"));
    STRCMP_EQUAL("37", (const char *)hashtable_get (output, "error_code_curl"));
    POINTERS_EQUAL(NULL, hashtable_get (output, "response_code"));
    hashtable_remove_all (output);
    free (url);

    free (real_path);
    free (path);
    hashtable_free (output);
}

/*
 * Test functions:
 *   weeurl_option_add_to_infolist
 */

TEST(CoreUrl, AddToInfolist)
{
    /* TODO: write tests */
}
