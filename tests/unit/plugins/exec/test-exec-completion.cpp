/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test exec completion functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include <stdlib.h>
#include <string.h>
#include "src/core/core-arraylist.h"
#include "src/core/core-config-file.h"
#include "src/gui/gui-buffer.h"
#include "src/gui/gui-completion.h"
#include "src/plugins/weechat-plugin.h"
#include "src/plugins/exec/exec.h"
#include "src/plugins/exec/exec-config.h"

extern int exec_completion_commands_ids_cb (const void *pointer, void *data,
                                            const char *completion_item,
                                            struct t_gui_buffer *buffer,
                                            struct t_gui_completion *completion);
}

#define WEE_CHECK_COMPLETION_WORD(__word, __index)                      \
    STRCMP_EQUAL(__word,                                                \
                 ((struct t_gui_completion_word *)arraylist_get (       \
                     completion->list, __index))->word);

TEST_GROUP(ExecCompletion)
{
};

/*
 * Test functions:
 *   exec_completion_commands_ids_cb
 */

TEST(ExecCompletion, CommandsIds)
{
    struct t_gui_completion *completion;
    struct t_exec_cmd *ptr_exec_cmd;
    int i;

    /* No commands. */
    completion = gui_completion_new (NULL, gui_buffers);
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_completion_commands_ids_cb (NULL, NULL,
                                                 "exec_commands_ids",
                                                 gui_buffers, completion));
    LONGS_EQUAL(0, arraylist_size (completion->list));
    gui_completion_free (completion);

    /* Commands 0 to 10, with a name for command 1. */
    for (i = 0; i <= 10; i++)
    {
        ptr_exec_cmd = exec_add ();
        CHECK(ptr_exec_cmd);
        if (i == 1)
            ptr_exec_cmd->name = strdup ("test");
    }
    completion = gui_completion_new (NULL, gui_buffers);
    LONGS_EQUAL(WEECHAT_RC_OK,
                exec_completion_commands_ids_cb (NULL, NULL,
                                                 "exec_commands_ids",
                                                 gui_buffers, completion));
    LONGS_EQUAL(12, arraylist_size (completion->list));
    WEE_CHECK_COMPLETION_WORD("0", 0);
    WEE_CHECK_COMPLETION_WORD("1", 1);
    WEE_CHECK_COMPLETION_WORD("10", 2);
    WEE_CHECK_COMPLETION_WORD("2", 3);
    WEE_CHECK_COMPLETION_WORD("9", 10);
    WEE_CHECK_COMPLETION_WORD("test", 11);
    gui_completion_free (completion);

    exec_free_all ();
}
