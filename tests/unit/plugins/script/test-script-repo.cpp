/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test script repository functions */

#include "CppUTest/TestHarness.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <zlib.h>
#include "src/core/core-dir.h"
#include "src/plugins/script/script-config.h"
#include "src/plugins/script/script-repo.h"
}

TEST_GROUP(ScriptRepo)
{
};

/*
 * Test functions:
 *   script_repo_script_name_valid
 */

TEST(ScriptRepo, ScriptNameValid)
{
    /* invalid script name */
    LONGS_EQUAL(0, script_repo_script_name_valid (NULL));
    LONGS_EQUAL(0, script_repo_script_name_valid (""));

    /* directory separator */
    LONGS_EQUAL(0, script_repo_script_name_valid ("/"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("/etc/passwd"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("../test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("../../test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("dir/test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test/"));

    /* Windows directory separator */
    LONGS_EQUAL(0, script_repo_script_name_valid ("\\"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("..\\test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("dir\\test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test\\"));

    /* Windows drive separator */
    LONGS_EQUAL(0, script_repo_script_name_valid (":"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("c:"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("c:test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test:"));

    /* separator in lists of scripts sent to scripting plugins */
    LONGS_EQUAL(0, script_repo_script_name_valid (","));
    LONGS_EQUAL(0, script_repo_script_name_valid ("go.py,test"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test,"));

    /* separator in script actions */
    LONGS_EQUAL(0, script_repo_script_name_valid (" "));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test go"));
    LONGS_EQUAL(0, script_repo_script_name_valid (" test"));

    /* control chars, separators in diff command */
    LONGS_EQUAL(0, script_repo_script_name_valid ("\t"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("a\tb"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("a\rb"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("a\nb"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test\x01"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("test\x1f"));

    /* leading "-" read as option by scripting plugins */
    LONGS_EQUAL(0, script_repo_script_name_valid ("-"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("-a"));
    LONGS_EQUAL(0, script_repo_script_name_valid ("-qgo"));

    /*
     * "." and ".." are accepted: they are single path components and the
     * script extension is always appended to the name, so they can not be
     * used to escape the scripts directory
     */
    LONGS_EQUAL(1, script_repo_script_name_valid ("."));
    LONGS_EQUAL(1, script_repo_script_name_valid (".."));

    /* valid script name */
    LONGS_EQUAL(1, script_repo_script_name_valid ("a"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("go"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("iset"));
    LONGS_EQUAL(1, script_repo_script_name_valid (".test"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("test.py"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("buffer_autoset"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("weechat-script"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("test-"));
    LONGS_EQUAL(1, script_repo_script_name_valid ("noël"));
}

TEST_GROUP(ScriptRepoWithFile)
{
    char *xml_filename;

    /*
     * Write the repository file (gzip compressed).
     */

    void write_repo_file (const char *content)
    {
        gzFile file;

        file = gzopen (xml_filename, "w");
        CHECK(file);
        if (content[0])
            CHECK(gzputs (file, content) > 0);
        gzclose (file);
    }

    void setup ()
    {
        xml_filename = script_config_get_xml_filename ();
        CHECK(xml_filename);
        dir_mkdir_parents (xml_filename, 0700);
        rmdir (xml_filename);
    }

    void teardown ()
    {
        script_repo_remove_all ();
        unlink (xml_filename);
        free (xml_filename);
    }
};

/*
 * Test functions:
 *   script_repo_file_read
 */

TEST(ScriptRepoWithFile, FileReadErrors)
{
    const unsigned char corrupted_gzip[] = {
        0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03,
        0x07, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    FILE *file;

    /* file not found */
    unlink (xml_filename);
    LONGS_EQUAL(0, script_repo_file_read (1));
    POINTERS_EQUAL(NULL, scripts_repo);

    /* empty file */
    write_repo_file ("");
    LONGS_EQUAL(1, script_repo_file_read (1));
    POINTERS_EQUAL(NULL, scripts_repo);
    LONGS_EQUAL(0, script_repo_count);

    /* not a list of scripts */
    write_repo_file ("test\n<html>\n</html>\n");
    LONGS_EQUAL(1, script_repo_file_read (1));
    POINTERS_EQUAL(NULL, scripts_repo);

    /* valid gzip header with corrupted data (invalid block type) */
    file = fopen (xml_filename, "wb");
    CHECK(file);
    LONGS_EQUAL(sizeof (corrupted_gzip),
                fwrite (corrupted_gzip, 1, sizeof (corrupted_gzip), file));
    fclose (file);
    LONGS_EQUAL(1, script_repo_file_read (1));
    POINTERS_EQUAL(NULL, scripts_repo);
    LONGS_EQUAL(0, script_repo_count);
}
