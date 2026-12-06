/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test alias info and infolists */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "src/core/core-infolist.h"
#include "src/core/core-string.h"
#include "src/core/hook/hook-infolist.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/alias/alias.h"
}

TEST_GROUP(AliasInfo)
{
    /*
     * Get an infolist and return the names of items, separated by "|",
     * NULL if the infolist is not returned.
     *
     * Note: result must be freed after use.
     */
    char *
    infolist_names (const char *infolist_name, void *pointer,
                    const char *arguments)
    {
        struct t_infolist *infolist;
        char **names;

        infolist = hook_infolist_get (NULL, infolist_name, pointer,
                                      arguments);
        if (!infolist)
            return NULL;
        names = string_dyn_alloc (256);
        CHECK(names);
        while (infolist_next (infolist))
        {
            if ((*names)[0])
                string_dyn_concat (names, "|", -1);
            string_dyn_concat (names, infolist_string (infolist, "name"), -1);
        }
        infolist_free (infolist);
        return string_dyn_free (names, 0);
    }

    void setup ()
    {
        run_cmd_quiet ("/mute /alias add test_1 /print one");
        run_cmd_quiet ("/mute /alias addcompletion %(nicks) test_2 "
                       "/print two");
    }

    void teardown ()
    {
        run_cmd_quiet ("/mute /unset -mask alias.completion.test_*");
        run_cmd_quiet ("/mute /unset -mask alias.cmd.test_*");
    }
};

/*
 * Test functions:
 *   alias_info_infolist_alias_cb
 */

TEST(AliasInfo, InfolistAlias)
{
    struct t_infolist *infolist;
    char *str;

    /* Invalid pointer. */
    POINTERS_EQUAL(NULL, infolist_names ("alias", (void *)gui_buffers, NULL));

    /* One alias. */
    infolist = hook_infolist_get (NULL, "alias", alias_search ("test_2"),
                                  NULL);
    CHECK(infolist);
    CHECK(infolist_next (infolist));
    STRCMP_EQUAL("test_2", infolist_string (infolist, "name"));
    STRCMP_EQUAL("/print two", infolist_string (infolist, "command"));
    STRCMP_EQUAL("%(nicks)", infolist_string (infolist, "completion"));
    POINTERS_EQUAL(NULL, infolist_next (infolist));
    infolist_free (infolist);

    /* All aliases. */
    str = infolist_names ("alias", NULL, NULL);
    CHECK(strstr (str, "|test_1|test_2|"));
    CHECK(strstr (str, "|wii|"));
    free (str);
    str = infolist_names ("alias", NULL, "");
    CHECK(strstr (str, "|test_1|test_2|"));
    free (str);

    /* Aliases matching a mask (case sensitive). */
    str = infolist_names ("alias", NULL, "test_*");
    STRCMP_EQUAL("test_1|test_2", str);
    free (str);
    str = infolist_names ("alias", NULL, "TEST_*");
    STRCMP_EQUAL("", str);
    free (str);
}

/*
 * Test functions:
 *   alias_info_infolist_alias_default_cb
 */

TEST(AliasInfo, InfolistAliasDefault)
{
    struct t_infolist *infolist;
    int count;

    infolist = hook_infolist_get (NULL, "alias_default", NULL, NULL);
    CHECK(infolist);
    count = 0;
    while (infolist_next (infolist))
    {
        if (count == 0)
        {
            STRCMP_EQUAL("aaway", infolist_string (infolist, "name"));
            STRCMP_EQUAL("allserv /away",
                         infolist_string (infolist, "command"));
            POINTERS_EQUAL(NULL, infolist_string (infolist, "completion"));
        }
        if (strcmp (infolist_string (infolist, "name"), "msgbuf") == 0)
        {
            STRCMP_EQUAL("%(buffers_plugins_names)",
                         infolist_string (infolist, "completion"));
        }
        count++;
    }
    LONGS_EQUAL(32, count);
    infolist_free (infolist);
}
