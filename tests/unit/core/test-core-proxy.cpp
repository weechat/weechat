/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test proxy functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <string.h>
#include "src/core/core-config.h"
#include "src/core/core-config-file.h"
#include "src/core/core-hdata.h"
#include "src/core/core-hook.h"
#include "src/core/core-infolist.h"
#include "src/core/core-proxy.h"

extern int config_weechat_proxy_read_cb (const void *pointer, void *data,
                                         struct t_config_file *config_file,
                                         struct t_config_section *section,
                                         const char *option_name,
                                         const char *value);
}

TEST_GROUP(CoreProxy)
{
    void setup ()
    {
        /* Tests require no proxies defined. */
        POINTERS_EQUAL(NULL, weechat_proxies);
    }

    void teardown ()
    {
        /* Free temporary proxies left by a failed test. */
        proxy_use_temp_proxies ();
        proxy_free_all ();
    }
};

/*
 * Check the options of a proxy.
 */

void
test_proxy_check (struct t_proxy *proxy, const char *name, int type,
                  int ipv6, const char *address, int port,
                  const char *username, const char *password)
{
    char option_name[256];
    int i;

    CHECK(proxy);
    STRCMP_EQUAL(name, proxy->name);
    for (i = 0; i < PROXY_NUM_OPTIONS; i++)
    {
        CHECK(proxy->options[i]);
        snprintf (option_name, sizeof (option_name),
                  "%s.%s", name, proxy_option_string[i]);
        STRCMP_EQUAL(option_name, proxy->options[i]->name);
        POINTERS_EQUAL(proxy->options[i],
                       config_file_search_option (weechat_config_file,
                                                  weechat_config_section_proxy,
                                                  option_name));
    }
    LONGS_EQUAL(type, CONFIG_ENUM(proxy->options[PROXY_OPTION_TYPE]));
    LONGS_EQUAL(ipv6, CONFIG_ENUM(proxy->options[PROXY_OPTION_IPV6]));
    STRCMP_EQUAL(address, CONFIG_STRING(proxy->options[PROXY_OPTION_ADDRESS]));
    LONGS_EQUAL(port, CONFIG_INTEGER(proxy->options[PROXY_OPTION_PORT]));
    STRCMP_EQUAL(username,
                 CONFIG_STRING(proxy->options[PROXY_OPTION_USERNAME]));
    STRCMP_EQUAL(password,
                 CONFIG_STRING(proxy->options[PROXY_OPTION_PASSWORD]));
}

/*
 * Test functions:
 *   proxy_search_option
 */

TEST(CoreProxy, SearchOption)
{
    LONGS_EQUAL(-1, proxy_search_option (NULL));
    LONGS_EQUAL(-1, proxy_search_option (""));
    LONGS_EQUAL(-1, proxy_search_option ("xxx"));
    LONGS_EQUAL(-1, proxy_search_option ("TYPE"));

    LONGS_EQUAL(PROXY_OPTION_TYPE, proxy_search_option ("type"));
    LONGS_EQUAL(PROXY_OPTION_IPV6, proxy_search_option ("ipv6"));
    LONGS_EQUAL(PROXY_OPTION_ADDRESS, proxy_search_option ("address"));
    LONGS_EQUAL(PROXY_OPTION_PORT, proxy_search_option ("port"));
    LONGS_EQUAL(PROXY_OPTION_USERNAME, proxy_search_option ("username"));
    LONGS_EQUAL(PROXY_OPTION_PASSWORD, proxy_search_option ("password"));
}

/*
 * Test functions:
 *   proxy_search_type
 */

TEST(CoreProxy, SearchType)
{
    LONGS_EQUAL(-1, proxy_search_type (NULL));
    LONGS_EQUAL(-1, proxy_search_type (""));
    LONGS_EQUAL(-1, proxy_search_type ("xxx"));
    LONGS_EQUAL(-1, proxy_search_type ("HTTP"));

    LONGS_EQUAL(PROXY_TYPE_HTTP, proxy_search_type ("http"));
    LONGS_EQUAL(PROXY_TYPE_SOCKS4, proxy_search_type ("socks4"));
    LONGS_EQUAL(PROXY_TYPE_SOCKS5, proxy_search_type ("socks5"));
}

/*
 * Test functions:
 *   proxy_new
 *   proxy_new_with_options
 *   proxy_create_option
 *   proxy_valid
 *   proxy_search
 *   proxy_free
 *   proxy_free_all
 */

TEST(CoreProxy, New)
{
    struct t_proxy *ptr_proxy1, *ptr_proxy2, *ptr_proxy3;

    /* Invalid arguments. */
    POINTERS_EQUAL(NULL, proxy_new (NULL, "http", "auto", "127.0.0.1",
                                    "8080", NULL, NULL));
    POINTERS_EQUAL(NULL, proxy_new ("", "http", "auto", "127.0.0.1",
                                    "8080", NULL, NULL));
    POINTERS_EQUAL(NULL, proxy_new ("test", NULL, "auto", "127.0.0.1",
                                    "8080", NULL, NULL));
    POINTERS_EQUAL(NULL, proxy_new ("test", "xxx", "auto", "127.0.0.1",
                                    "8080", NULL, NULL));
    POINTERS_EQUAL(NULL, weechat_proxies);

    /* Proxy without username/password. */
    ptr_proxy1 = proxy_new ("test1", "http", "auto", "127.0.0.1", "8080",
                            NULL, NULL);
    test_proxy_check (ptr_proxy1, "test1", PROXY_TYPE_HTTP, PROXY_IPV6_AUTO,
                      "127.0.0.1", 8080, "", "");
    POINTERS_EQUAL(ptr_proxy1, weechat_proxies);
    POINTERS_EQUAL(ptr_proxy1, last_weechat_proxy);
    POINTERS_EQUAL(NULL, ptr_proxy1->prev_proxy);
    POINTERS_EQUAL(NULL, ptr_proxy1->next_proxy);

    /* Proxy with same name: not allowed. */
    POINTERS_EQUAL(NULL, proxy_new ("test1", "socks5", "auto", "127.0.0.1",
                                    "1080", NULL, NULL));

    /* Proxy with username/password, NULL address. */
    ptr_proxy2 = proxy_new ("test2", "socks5", "force", NULL, "1080",
                            "user", "${sec.data.pass}");
    test_proxy_check (ptr_proxy2, "test2", PROXY_TYPE_SOCKS5,
                      PROXY_IPV6_FORCE, "", 1080, "user",
                      "${sec.data.pass}");

    ptr_proxy3 = proxy_new ("test3", "socks4", "disable", "proxy.example.com",
                            "3128", "user3", "pass3");
    test_proxy_check (ptr_proxy3, "test3", PROXY_TYPE_SOCKS4,
                      PROXY_IPV6_DISABLE, "proxy.example.com", 3128, "user3",
                      "pass3");

    /* Check list. */
    POINTERS_EQUAL(ptr_proxy1, weechat_proxies);
    POINTERS_EQUAL(ptr_proxy3, last_weechat_proxy);
    POINTERS_EQUAL(ptr_proxy2, ptr_proxy1->next_proxy);
    POINTERS_EQUAL(ptr_proxy1, ptr_proxy2->prev_proxy);
    POINTERS_EQUAL(ptr_proxy3, ptr_proxy2->next_proxy);
    POINTERS_EQUAL(ptr_proxy2, ptr_proxy3->prev_proxy);

    /* proxy_valid */
    LONGS_EQUAL(0, proxy_valid (NULL));
    LONGS_EQUAL(0, proxy_valid ((struct t_proxy *)0x1));
    LONGS_EQUAL(1, proxy_valid (ptr_proxy1));
    LONGS_EQUAL(1, proxy_valid (ptr_proxy2));
    LONGS_EQUAL(1, proxy_valid (ptr_proxy3));

    /* proxy_search */
    POINTERS_EQUAL(NULL, proxy_search (NULL));
    POINTERS_EQUAL(NULL, proxy_search (""));
    POINTERS_EQUAL(NULL, proxy_search ("xxx"));
    POINTERS_EQUAL(NULL, proxy_search ("TEST1"));
    POINTERS_EQUAL(ptr_proxy1, proxy_search ("test1"));
    POINTERS_EQUAL(ptr_proxy2, proxy_search ("test2"));
    POINTERS_EQUAL(ptr_proxy3, proxy_search ("test3"));

    /* Free proxy in the middle of list: options are removed. */
    proxy_free (ptr_proxy2);
    LONGS_EQUAL(0, proxy_valid (ptr_proxy2));
    POINTERS_EQUAL(NULL, proxy_search ("test2"));
    POINTERS_EQUAL(NULL,
                   config_file_search_option (weechat_config_file,
                                              weechat_config_section_proxy,
                                              "test2.type"));
    POINTERS_EQUAL(ptr_proxy3, ptr_proxy1->next_proxy);
    POINTERS_EQUAL(ptr_proxy1, ptr_proxy3->prev_proxy);

    /* Free last proxy. */
    proxy_free (ptr_proxy3);
    POINTERS_EQUAL(ptr_proxy1, weechat_proxies);
    POINTERS_EQUAL(ptr_proxy1, last_weechat_proxy);
    POINTERS_EQUAL(NULL, ptr_proxy1->next_proxy);

    /* Free first proxy. */
    proxy_new ("test4", "http", "auto", "127.0.0.1", "8080", NULL, NULL);
    proxy_free (ptr_proxy1);
    STRCMP_EQUAL("test4", weechat_proxies->name);
    POINTERS_EQUAL(weechat_proxies, last_weechat_proxy);
    POINTERS_EQUAL(NULL, weechat_proxies->prev_proxy);

    /* Free with NULL pointer: no crash. */
    proxy_free (NULL);

    proxy_free_all ();
    POINTERS_EQUAL(NULL, weechat_proxies);
    POINTERS_EQUAL(NULL, last_weechat_proxy);
    POINTERS_EQUAL(NULL,
                   config_file_search_option (weechat_config_file,
                                              weechat_config_section_proxy,
                                              "test4.type"));
}

/*
 * Test functions:
 *   proxy_set
 *   proxy_set_name
 */

TEST(CoreProxy, Set)
{
    struct t_proxy *ptr_proxy, *ptr_proxy2;

    ptr_proxy = proxy_new ("test", "http", "auto", "127.0.0.1", "8080",
                           NULL, NULL);
    CHECK(ptr_proxy);

    LONGS_EQUAL(0, proxy_set (NULL, NULL, NULL));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, NULL, NULL));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "type", NULL));
    LONGS_EQUAL(0, proxy_set (NULL, "type", "socks5"));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "xxx", "value"));

    LONGS_EQUAL(1, proxy_set (ptr_proxy, "type", "socks5"));
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "ipv6", "force"));
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "address", "proxy.example.com"));
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "port", "1080"));
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "username", "user"));
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "password", "pass"));
    test_proxy_check (ptr_proxy, "test", PROXY_TYPE_SOCKS5, PROXY_IPV6_FORCE,
                      "proxy.example.com", 1080, "user", "pass");

    /* Same value: OK. */
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "port", "1080"));

    /* Invalid values: error, options are unchanged. */
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "type", "xxx"));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "ipv6", "xxx"));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "port", "xxx"));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "port", "-1"));
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "port", "65536"));
    test_proxy_check (ptr_proxy, "test", PROXY_TYPE_SOCKS5, PROXY_IPV6_FORCE,
                      "proxy.example.com", 1080, "user", "pass");

    /* Rename proxy: options are renamed too. */
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "name", "test2"));
    test_proxy_check (ptr_proxy, "test2", PROXY_TYPE_SOCKS5,
                      PROXY_IPV6_FORCE, "proxy.example.com", 1080, "user",
                      "pass");
    POINTERS_EQUAL(NULL, proxy_search ("test"));
    POINTERS_EQUAL(ptr_proxy, proxy_search ("test2"));
    POINTERS_EQUAL(NULL,
                   config_file_search_option (weechat_config_file,
                                              weechat_config_section_proxy,
                                              "test.type"));

    /* Rename proxy with empty name: error. */
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "name", ""));
    STRCMP_EQUAL("test2", ptr_proxy->name);

    /* Rename proxy with same name: OK (nothing changed). */
    LONGS_EQUAL(1, proxy_set (ptr_proxy, "name", "test2"));
    STRCMP_EQUAL("test2", ptr_proxy->name);

    /* Rename proxy with the name of another proxy: error. */
    ptr_proxy2 = proxy_new ("other", "http", "auto", "127.0.0.1", "8080",
                            NULL, NULL);
    CHECK(ptr_proxy2);
    LONGS_EQUAL(0, proxy_set (ptr_proxy, "name", "other"));
    test_proxy_check (ptr_proxy, "test2", PROXY_TYPE_SOCKS5,
                      PROXY_IPV6_FORCE, "proxy.example.com", 1080, "user",
                      "pass");
    test_proxy_check (ptr_proxy2, "other", PROXY_TYPE_HTTP, PROXY_IPV6_AUTO,
                      "127.0.0.1", 8080, "", "");
    POINTERS_EQUAL(ptr_proxy2, proxy_search ("other"));

    proxy_free (ptr_proxy);
    proxy_free (ptr_proxy2);
}

/*
 * Test functions:
 *   proxy_alloc
 *   proxy_create_option_temp
 *   proxy_use_temp_proxies
 */

TEST(CoreProxy, UseTempProxies)
{
    struct t_proxy *ptr_temp_proxy1, *ptr_temp_proxy2, *ptr_proxy;

    POINTERS_EQUAL(NULL, weechat_temp_proxies);

    /* Temporary proxy with some options (others have default value). */
    ptr_temp_proxy1 = proxy_alloc ("temp1");
    CHECK(ptr_temp_proxy1);
    STRCMP_EQUAL("temp1", ptr_temp_proxy1->name);
    POINTERS_EQUAL(NULL, ptr_temp_proxy1->options[PROXY_OPTION_TYPE]);
    POINTERS_EQUAL(NULL, ptr_temp_proxy1->prev_proxy);
    POINTERS_EQUAL(NULL, ptr_temp_proxy1->next_proxy);
    proxy_create_option_temp (ptr_temp_proxy1, PROXY_OPTION_TYPE, "socks5");
    proxy_create_option_temp (ptr_temp_proxy1, PROXY_OPTION_PORT, "1080");
    CHECK(ptr_temp_proxy1->options[PROXY_OPTION_TYPE]);
    CHECK(ptr_temp_proxy1->options[PROXY_OPTION_PORT]);

    /* Temporary proxy without options (all have default value). */
    ptr_temp_proxy2 = proxy_alloc ("temp2");
    CHECK(ptr_temp_proxy2);

    weechat_temp_proxies = ptr_temp_proxy1;
    ptr_temp_proxy1->next_proxy = ptr_temp_proxy2;
    ptr_temp_proxy2->prev_proxy = ptr_temp_proxy1;
    last_weechat_temp_proxy = ptr_temp_proxy2;

    proxy_use_temp_proxies ();

    POINTERS_EQUAL(NULL, weechat_temp_proxies);
    POINTERS_EQUAL(NULL, last_weechat_temp_proxy);

    ptr_proxy = proxy_search ("temp1");
    test_proxy_check (ptr_proxy, "temp1", PROXY_TYPE_SOCKS5, PROXY_IPV6_AUTO,
                      "127.0.0.1", 1080, "", "");
    POINTERS_EQUAL(ptr_proxy, weechat_proxies);

    ptr_proxy = proxy_search ("temp2");
    test_proxy_check (ptr_proxy, "temp2", PROXY_TYPE_HTTP, PROXY_IPV6_AUTO,
                      "127.0.0.1", 3128, "", "");
    POINTERS_EQUAL(ptr_proxy, last_weechat_proxy);

    /* No temporary proxies: nothing is done. */
    proxy_use_temp_proxies ();
    POINTERS_EQUAL(NULL, weechat_temp_proxies);
}

/*
 * Test functions:
 *   config_weechat_proxy_read_cb (in core-config.c)
 *   proxy_use_temp_proxies
 */

TEST(CoreProxy, ReadConfig)
{
    struct t_proxy *ptr_proxy;

    POINTERS_EQUAL(NULL, weechat_temp_proxies);

    /* Option without dot: ignored. */
    config_weechat_proxy_read_cb (NULL, NULL, weechat_config_file,
                                  weechat_config_section_proxy,
                                  "type", "socks5");
    POINTERS_EQUAL(NULL, weechat_temp_proxies);

    /* Proxy name with dots. */
    config_weechat_proxy_read_cb (NULL, NULL, weechat_config_file,
                                  weechat_config_section_proxy,
                                  "proxy.example.com.type", "socks5");
    config_weechat_proxy_read_cb (NULL, NULL, weechat_config_file,
                                  weechat_config_section_proxy,
                                  "proxy.example.com.port", "1080");
    config_weechat_proxy_read_cb (NULL, NULL, weechat_config_file,
                                  weechat_config_section_proxy,
                                  "simple.address", "localhost");
    CHECK(weechat_temp_proxies);
    STRCMP_EQUAL("proxy.example.com", weechat_temp_proxies->name);
    CHECK(weechat_temp_proxies->next_proxy);
    STRCMP_EQUAL("simple", weechat_temp_proxies->next_proxy->name);
    POINTERS_EQUAL(NULL, weechat_temp_proxies->next_proxy->next_proxy);

    proxy_use_temp_proxies ();

    ptr_proxy = proxy_search ("proxy.example.com");
    test_proxy_check (ptr_proxy, "proxy.example.com", PROXY_TYPE_SOCKS5,
                      PROXY_IPV6_AUTO, "127.0.0.1", 1080, "", "");
    ptr_proxy = proxy_search ("simple");
    test_proxy_check (ptr_proxy, "simple", PROXY_TYPE_HTTP,
                      PROXY_IPV6_AUTO, "localhost", 3128, "", "");
}

/*
 * Test functions:
 *   proxy_hdata_proxy_cb
 */

TEST(CoreProxy, Hdata)
{
    struct t_hdata *hdata;
    struct t_proxy *ptr_proxy1, *ptr_proxy2;

    ptr_proxy1 = proxy_new ("test1", "http", "auto", "127.0.0.1", "8080",
                            NULL, NULL);
    ptr_proxy2 = proxy_new ("test2", "socks5", "auto", "127.0.0.1", "1080",
                            NULL, NULL);

    hdata = hook_hdata_get (NULL, "proxy");
    CHECK(hdata);

    POINTERS_EQUAL(ptr_proxy1, hdata_get_list (hdata, "weechat_proxies"));
    POINTERS_EQUAL(ptr_proxy2, hdata_get_list (hdata, "last_weechat_proxy"));
    STRCMP_EQUAL("test1", hdata_string (hdata, ptr_proxy1, "name"));
    POINTERS_EQUAL(ptr_proxy2, hdata_pointer (hdata, ptr_proxy1, "next_proxy"));
    POINTERS_EQUAL(ptr_proxy1, hdata_pointer (hdata, ptr_proxy2, "prev_proxy"));
    LONGS_EQUAL(1, hdata_check_pointer (hdata, NULL, ptr_proxy2));
    LONGS_EQUAL(0, hdata_check_pointer (hdata, NULL, (void *)0x1));
}

/*
 * Test functions:
 *   proxy_add_to_infolist
 */

TEST(CoreProxy, AddToInfolist)
{
    struct t_infolist *infolist;
    struct t_proxy *ptr_proxy;

    ptr_proxy = proxy_new ("test", "socks5", "force", "proxy.example.com",
                           "1080", "user", "pass");
    CHECK(ptr_proxy);

    infolist = infolist_new (NULL);
    CHECK(infolist);

    LONGS_EQUAL(0, proxy_add_to_infolist (NULL, NULL));
    LONGS_EQUAL(0, proxy_add_to_infolist (infolist, NULL));
    LONGS_EQUAL(0, proxy_add_to_infolist (NULL, ptr_proxy));
    POINTERS_EQUAL(NULL, infolist->items);

    LONGS_EQUAL(1, proxy_add_to_infolist (infolist, ptr_proxy));
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("test", infolist_string (infolist, "name"));
    LONGS_EQUAL(PROXY_TYPE_SOCKS5, infolist_integer (infolist, "type"));
    STRCMP_EQUAL("socks5", infolist_string (infolist, "type_string"));
    LONGS_EQUAL(PROXY_IPV6_FORCE, infolist_integer (infolist, "ipv6"));
    STRCMP_EQUAL("proxy.example.com", infolist_string (infolist, "address"));
    LONGS_EQUAL(1080, infolist_integer (infolist, "port"));
    STRCMP_EQUAL("user", infolist_string (infolist, "username"));
    STRCMP_EQUAL("pass", infolist_string (infolist, "password"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));

    infolist_free (infolist);
}

/*
 * Test functions:
 *   proxy_print_log
 */

TEST(CoreProxy, PrintLog)
{
    /* No proxies. */
    proxy_print_log ();

    proxy_new ("test", "socks5", "force", "proxy.example.com", "1080",
               "user", "pass");
    proxy_print_log ();
}
