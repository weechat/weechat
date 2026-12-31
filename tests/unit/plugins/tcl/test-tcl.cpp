/*
 * SPDX-FileCopyrightText: 2026 Johannes Kuhn <git@dasbrain.pw>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test Tcl plugin functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tcl.h>
#include "src/plugins/plugin-script.h"

/* Functions of Tcl < 8.6.11 have other names. */
#if (TCL_MAJOR_VERSION < 9) && !defined(Tcl_GetParent)
#define Tcl_GetParent Tcl_GetMaster
#define Tcl_GetChild Tcl_GetSlave
#endif

extern Tcl_Interp *tcl_root_interp;
extern unsigned long tcl_interp_count;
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
    snprintf (name, sizeof (name), "script%lu", tcl_interp_count);
    POINTERS_EQUAL(script->interpreter,
                   Tcl_GetChild (tcl_root_interp, name));
    weechat_tcl_unload (script);
    POINTERS_EQUAL(NULL, Tcl_GetChild (tcl_root_interp, name));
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
