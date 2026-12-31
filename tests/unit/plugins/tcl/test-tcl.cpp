/*
 * SPDX-FileCopyrightText: 2026 Johannes Kuhn <git@dasbrain.pw>
 * SPDX-FileCopyrightText: 2027 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test Tcl plugin functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tcl.h>
#include "src/core/core-string.h"
#include "src/plugins/plugin-script.h"

/* Functions of Tcl < 8.6.11 have other names. */
#if (TCL_MAJOR_VERSION < 9) && !defined(Tcl_GetParent)
#define Tcl_GetParent Tcl_GetMaster
#define Tcl_GetChild Tcl_GetSlave
#endif

extern Tcl_Interp *tcl_root_interp;
extern unsigned long tcl_interp_count;
extern struct t_plugin_script *tcl_current_script;
extern struct t_plugin_script *weechat_tcl_search_script_with_command (const char *command);
extern int weechat_tcl_root_interp_init (void);
extern struct t_plugin_script *weechat_tcl_load (const char *filename,
                                                 const char *code);
extern void weechat_tcl_unload (struct t_plugin_script *script);
}

#define TEST_TCL_SCRIPT(__name)                                         \
    "weechat::register " __name " test 1.0 GPL3 test {} {}\n"

TEST_GROUP(Tcl)
{
};

/*
 * Test functions:
 *   weechat_tcl_interp_new
 */

TEST(Tcl, InterpNew)
{
    struct t_plugin_script *script;
    char name[64];

    CHECK(tcl_root_interp);

    /* Script interpreter is a child with a generated name. */
    script = weechat_tcl_load ("/path/to/test_tcl_script.tcl",
                               TEST_TCL_SCRIPT("test_tcl_script"));
    CHECK(script);
    POINTERS_EQUAL(tcl_root_interp,
                   Tcl_GetParent ((Tcl_Interp *)script->interpreter));
    snprintf (name, sizeof (name), "__weechat_script%lu", tcl_interp_count);
    POINTERS_EQUAL(script->interpreter,
                   Tcl_GetChild (tcl_root_interp, name));
    weechat_tcl_unload (script);
    POINTERS_EQUAL(NULL, Tcl_GetChild (tcl_root_interp, name));
}

/*
 * Test functions:
 *   weechat_tcl_redirect_output
 *   weechat_tcl_search_script_with_command
 *   weechat_tcl_eval_in_script
 *   weechat_tcl_is_thread_errorproc
 *   weechat_tcl_root_unknown
 */

TEST(Tcl, RootUnknown)
{
    struct t_plugin_script *script1, *script2;

    script1 = weechat_tcl_load (
        "/path/to/test_tcl_script1.tcl",
        TEST_TCL_SCRIPT("test_tcl_script1")
        "proc test_both {} { return script1 }\n"
        "proc test_first {value} {\n"
        "  weechat::print {} \"first: $value\"\n"
        "  return \"result $value\"\n"
        "}\n"
        "proc test_error {args} { error {this is an error} {} {MY CODE} }\n");
    CHECK(script1);
    script2 = weechat_tcl_load (
        "/path/to/test_tcl_script2.tcl",
        TEST_TCL_SCRIPT("test_tcl_script2")
        "proc test_both {} { return script2 }\n");
    CHECK(script2);

    /* Search script with a command. */
    POINTERS_EQUAL(NULL, tcl_current_script);
    POINTERS_EQUAL(NULL,
                   weechat_tcl_search_script_with_command ("test_unknown"));
    POINTERS_EQUAL(script1,
                   weechat_tcl_search_script_with_command ("test_first"));
    POINTERS_EQUAL(script1,
                   weechat_tcl_search_script_with_command ("test_both"));
    tcl_current_script = script2;
    POINTERS_EQUAL(script1,
                   weechat_tcl_search_script_with_command ("test_first"));
    POINTERS_EQUAL(script2,
                   weechat_tcl_search_script_with_command ("test_both"));

    /* Command of another script, the current script is restored. */
    record_start ();
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp, "test_first {a b}"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "", "first: a b", NULL);
    STRCMP_EQUAL("result a b", Tcl_GetStringResult (tcl_root_interp));
    POINTERS_EQUAL(script2, tcl_current_script);
    LONGS_EQUAL(0, script1->running);
    LONGS_EQUAL(0, script2->running);

    /* Command of the current script. */
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp, "test_both"));
    STRCMP_EQUAL("script2", Tcl_GetStringResult (tcl_root_interp));
    tcl_current_script = NULL;

    /* Error in the command. */
    LONGS_EQUAL(TCL_ERROR, Tcl_Eval (tcl_root_interp, "test_error"));
    STRCMP_EQUAL("this is an error", Tcl_GetStringResult (tcl_root_interp));
    STRCMP_EQUAL("MY CODE", Tcl_GetVar (tcl_root_interp, "::errorCode", 0));

    /* Command not found. */
    LONGS_EQUAL(TCL_ERROR, Tcl_Eval (tcl_root_interp, "test_unknown 1 2"));
    STRCMP_EQUAL("invalid command name \"test_unknown\"",
                 Tcl_GetStringResult (tcl_root_interp));

    /* Error procedure of threads: error displayed, but not returned. */
    record_start ();
    LONGS_EQUAL(TCL_OK,
                Tcl_Eval (tcl_root_interp, "test_unknown tid0x1234 {err 1}"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "tcl: unable to run function \"test_unknown\": "
                     "invalid command name \"test_unknown\"",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "=!=", "tcl: error: err 1", NULL);
    STRCMP_EQUAL("", Tcl_GetStringResult (tcl_root_interp));
    record_start ();
    LONGS_EQUAL(TCL_OK,
                Tcl_Eval (tcl_root_interp, "test_error tid0x1234 {err 2}"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=",
                     "tcl: unable to run function \"test_error\": "
                     "this is an error",
                     NULL);
    RECORD_CHECK_MSG("core.weechat", "=!=", "tcl: error: err 2", NULL);

    /* Background error. */
    record_start ();
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp, "bgerror {err 3}"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "=!=", "tcl: error: err 3", NULL);

    /* Commands of the Tcl library, used by the root interpreter. */
    POINTERS_EQUAL(NULL,
                   weechat_tcl_search_script_with_command ("::tcl::test"));
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp,
                                  "clock format 0 -gmt 1 -format %Y-%m-%d"));
    STRCMP_EQUAL("1970-01-01", Tcl_GetStringResult (tcl_root_interp));
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp, "auto_load parray"));
    STRCMP_EQUAL("1", Tcl_GetStringResult (tcl_root_interp));

    /* Output of the root interpreter is displayed. */
    record_start ();
    LONGS_EQUAL(TCL_OK, Tcl_Eval (tcl_root_interp, "puts {test output}"));
    record_stop ();
    RECORD_CHECK_MSG("core.weechat", "",
                     "tcl: stdout/stderr (?): test output", NULL);

    weechat_tcl_unload (script1);
    weechat_tcl_unload (script2);
}

/*
 * Test functions:
 *   weechat_tcl_root_interp_init
 */

TEST(Tcl, RootInterpInit)
{
    Tcl_Interp *root_interp;

    root_interp = tcl_root_interp;
    CHECK(root_interp);

    /* Root interpreter already created: it is used again. */
    LONGS_EQUAL(1, weechat_tcl_root_interp_init ());
    POINTERS_EQUAL(root_interp, tcl_root_interp);

    /* No root interpreter: a new one is created. */
    tcl_root_interp = NULL;
    LONGS_EQUAL(1, weechat_tcl_root_interp_init ());
    CHECK(tcl_root_interp);
    CHECK(tcl_root_interp != root_interp);
    Tcl_DeleteInterp (tcl_root_interp);

    tcl_root_interp = root_interp;
}
