/*
 * SPDX-FileCopyrightText: 2021-2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of WeeChat, the extensible chat client.
 *
 * WeeChat is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * WeeChat is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with WeeChat.  If not, see <http://www.gnu.org/licenses/>.
 */

/* Test typing functions */

#include "CppUTest/TestHarness.h"

#include "tests.h"

extern "C"
{
#include "src/plugins/typing/typing.h"

extern struct t_hook *typing_signal_buffer_closing;
extern struct t_hook *typing_timer;
extern struct t_hook *typing_signal_typing_set_nick;
}

TEST_GROUP(Typing)
{
};

/*
 * Test functions:
 *   typing_send_signal
 */

TEST(Typing, SendSignal)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_buffer_closing_signal_cb
 */

TEST(Typing, BufferClosingSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_input_text_changed_signal_cb
 */

TEST(Typing, InputTextChangedSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_input_text_for_buffer_modifier_cb
 */

TEST(Typing, InputTextForBufferModifierCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_status_self_status_map_cb
 */

TEST(Typing, StatusSelfStatusMapCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_status_nicks_status_map_cb
 */

TEST(Typing, StatusNicksStatusMapCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_status_nicks_hash_map_cb
 */

TEST(Typing, StatusNicksHashMapCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_timer_cb
 */

TEST(Typing, TimerCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_typing_set_nick_signal_cb
 */

TEST(Typing, TypingSetNickSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_typing_reset_buffer_signal_cb
 */

TEST(Typing, TypingResetBufferSignalCb)
{
    /* TODO: write tests */
}

/*
 * Test functions:
 *   typing_setup_hooks
 */

TEST(Typing, SetupHooks)
{
    /* default: typing disabled */
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    POINTERS_EQUAL(NULL, typing_timer);

    /* self typing only */
    run_cmd_quiet ("/mute /set typing.look.enabled_self on");
    CHECK(typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    CHECK(typing_timer);

    /* self and nicks typing */
    run_cmd_quiet ("/mute /set typing.look.enabled_nicks on");
    CHECK(typing_signal_buffer_closing);
    CHECK(typing_signal_typing_set_nick);
    CHECK(typing_timer);

    /* nicks typing only */
    run_cmd_quiet ("/mute /set typing.look.enabled_self off");
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    CHECK(typing_signal_typing_set_nick);
    CHECK(typing_timer);

    /* typing disabled */
    run_cmd_quiet ("/mute /set typing.look.enabled_nicks off");
    POINTERS_EQUAL(NULL, typing_signal_buffer_closing);
    POINTERS_EQUAL(NULL, typing_signal_typing_set_nick);
    POINTERS_EQUAL(NULL, typing_timer);
}
