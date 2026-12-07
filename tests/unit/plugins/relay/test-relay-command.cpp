/*
 * SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

/* Test relay commands */

#include "CppUTest/TestHarness.h"

#include "tests.h"
#include "tests-record.h"

extern "C"
{
#include <string.h>
#include "src/core/core-config-file.h"
#include "src/core/core-string.h"
#include "src/gui/gui-buffer.h"
#include "src/plugins/relay/relay.h"
#include "src/plugins/relay/relay-buffer.h"
#include "src/plugins/relay/relay-client.h"
#include "src/plugins/relay/relay-config.h"
#include "src/plugins/relay/relay-raw.h"
#include "src/plugins/relay/relay-remote.h"
#include "src/plugins/relay/relay-server.h"
}

#define TEST_SOCKET1 "%h/test_relay_cmd1.sock"
#define TEST_SOCKET2 "%h/test_relay_cmd2.sock"

#define WEE_CMD(__command)                                              \
    record_stop ();                                                     \
    record_start ();                                                    \
    run_cmd (__command);

#define WEE_CHECK_MSG(__message)                                        \
    RECORD_CHECK_MSG("core.weechat", "", __message, NULL);

#define WEE_CHECK_MSG_ERROR(__message)                                  \
    RECORD_CHECK_MSG("core.weechat", "=!=", __message, NULL);

TEST_GROUP(RelayCommand)
{
    void setup ()
    {
        /* Disable auto-open of relay buffer (it would pollute other tests). */
        config_file_option_set (relay_config_look_auto_open_buffer, "off", 1);
    }

    void teardown ()
    {
        record_stop ();
        run_cmd_quiet ("/mute /relay del unix.weechat");
        run_cmd_quiet ("/mute /relay del unix.api");
        run_cmd_quiet ("/mute /relay del ipv4.irc.test");
        relay_remote_free_all ();
        config_file_option_reset (relay_config_look_auto_open_buffer, 1);
    }
};

/*
 * Test functions:
 *   relay_command_relay
 *   relay_command_server_list
 *   relay_command_client_list
 */

TEST(RelayCommand, Relay)
{
    struct t_relay_server *ptr_server;
    struct t_relay_client *ptr_client;
    struct t_config_option *ptr_option;

    /* Errors. */
    WEE_CMD("/relay xxx");
    WEE_CHECK_MSG_ERROR("Error with command \"/relay xxx\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay add");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay add\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay add unix.weechat");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay add\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay del");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay del\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay start");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay start\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay restart");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay restart\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay stop");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/relay stop\" "
                        "(help on command: /help relay)");
    WEE_CMD("/relay del unix.weechat");
    WEE_CHECK_MSG_ERROR("relay: relay \"unix.weechat\" not found");
    WEE_CMD("/relay start unix.weechat");
    WEE_CHECK_MSG_ERROR("relay: relay \"unix.weechat\" not found");
    WEE_CMD("/relay restart unix.weechat");
    WEE_CHECK_MSG_ERROR("relay: relay \"unix.weechat\" not found");
    WEE_CMD("/relay stop unix.weechat");
    WEE_CHECK_MSG_ERROR("relay: relay \"unix.weechat\" not found");
    WEE_CMD("/relay add unix.xxx " TEST_SOCKET1);
    WEE_CHECK_MSG_ERROR("relay: error: unknown protocol \"xxx\"");
    WEE_CMD("/relay add unix.weechat.test " TEST_SOCKET1);
    WEE_CHECK_MSG_ERROR("relay: error: name is not allowed for protocol "
                        "\"weechat\"");
    WEE_CMD("/relay add weechat abc");
    WEE_CHECK_MSG_ERROR("relay: error: invalid port \"abc\"");
    WEE_CMD("/relay add weechat 65536");
    WEE_CHECK_MSG_ERROR("relay: error: invalid port \"65536\"");
    POINTERS_EQUAL(NULL, relay_servers);

    /* No relay. */
    WEE_CMD("/relay listrelay");
    WEE_CHECK_MSG("No server for relay");

    /* Add relays. */
    WEE_CMD("/relay add unix.weechat " TEST_SOCKET1);
    WEE_CHECK_MSG("relay: relay \"unix.weechat\" (path: " TEST_SOCKET1
                  ") added");
    ptr_server = relay_server_search ("unix.weechat");
    CHECK(ptr_server);
    CHECK(ptr_server->sock >= 0);
    WEE_CMD("/relay add unix.api " TEST_SOCKET2);
    WEE_CHECK_MSG("relay: relay \"unix.api\" (path: " TEST_SOCKET2
                  ") added");
    CHECK(relay_server_search ("unix.api"));

    /* Add relay: already exists, or path already used. */
    WEE_CMD("/relay add unix.weechat " TEST_SOCKET2);
    WEE_CHECK_MSG_ERROR("relay: error: relay for \"unix.weechat\" already "
                        "exists");
    WEE_CMD("/relay add unix.tls.weechat " TEST_SOCKET1);
    WEE_CHECK_MSG_ERROR("relay: error: path \"" TEST_SOCKET1 "\" is already "
                        "used");
    POINTERS_EQUAL(NULL, relay_server_search ("unix.tls.weechat"));

    /* List relays. */
    WEE_CMD("/relay listrelay");
    WEE_CHECK_MSG("Listening on:");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  path .*/test_relay_cmd1\\.sock, relay: unix\\.weechat, UNIX, "
        "started on: .+$");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  path .*/test_relay_cmd2\\.sock, relay: unix\\.api, UNIX, "
        "started on: .+$");

    /* Stop relay (twice). */
    WEE_CMD("/relay stop unix.weechat");
    LONGS_EQUAL(-1, ptr_server->sock);
    WEE_CMD("/relay stop unix.weechat");
    LONGS_EQUAL(-1, ptr_server->sock);
    WEE_CMD("/relay listrelay");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  path .*/test_relay_cmd1\\.sock, relay: unix\\.weechat, UNIX "
        "\\(not started\\)$");

    /* Start relay (twice). */
    WEE_CMD("/relay start unix.weechat");
    CHECK(ptr_server->sock >= 0);
    WEE_CMD("/relay start unix.weechat");
    CHECK(ptr_server->sock >= 0);

    /* Restart relay. */
    WEE_CMD("/relay restart unix.weechat");
    CHECK(ptr_server->sock >= 0);

    /* Replace relay. */
    WEE_CMD("/relay addreplace unix.weechat " TEST_SOCKET1);
    WEE_CHECK_MSG("relay: relay \"unix.weechat\" (path: " TEST_SOCKET1
                  ") updated");
    ptr_server = relay_server_search ("unix.weechat");
    CHECK(ptr_server);
    CHECK(ptr_server->sock >= 0);

    /* Replace relay with an error: relay is kept. */
    WEE_CMD("/relay addreplace unix.weechat " TEST_SOCKET2);
    WEE_CHECK_MSG_ERROR("relay: error: path \"" TEST_SOCKET2 "\" is already "
                        "used");
    ptr_server = relay_server_search ("unix.weechat");
    CHECK(ptr_server);
    CHECK(ptr_server->sock >= 0);
    ptr_option = config_file_search_option (relay_config_file,
                                            relay_config_section_path,
                                            "unix.weechat");
    CHECK(ptr_option);
    STRCMP_EQUAL(TEST_SOCKET1, CONFIG_STRING(ptr_option));

    /* Replace relay on a port with an error: relay is kept. */
    WEE_CMD("/relay add ipv4.irc.test 0");
    CHECK(relay_server_search ("ipv4.irc.test"));
    WEE_CMD("/relay addreplace ipv4.irc.test abc");
    WEE_CHECK_MSG_ERROR("relay: error: invalid port \"abc\"");
    CHECK(relay_server_search ("ipv4.irc.test"));
    ptr_option = config_file_search_option (relay_config_file,
                                            relay_config_section_port,
                                            "ipv4.irc.test");
    CHECK(ptr_option);
    LONGS_EQUAL(0, CONFIG_INTEGER(ptr_option));
    WEE_CMD("/relay del ipv4.irc.test");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^relay: relay \"ipv4\\.irc\\.test\" \\(port: [0-9]+\\) removed$");
    POINTERS_EQUAL(NULL, relay_server_search ("ipv4.irc.test"));

    /* List clients: no clients. */
    WEE_CMD("/relay list");
    WEE_CHECK_MSG("No connected client for relay");
    WEE_CMD("/relay listfull");
    WEE_CHECK_MSG("No client for relay");

    /* List clients: one client connected, then disconnected. */
    ptr_client = relay_client_new (-1, "test", ptr_server);
    CHECK(ptr_client);
    relay_client_set_status (ptr_client, RELAY_STATUS_CONNECTED);
    WEE_CMD("/relay list");
    WEE_CHECK_MSG("Connected clients for relay:");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  [0-9]+/weechat/test \\(connected\\), started on: "
        "[^,]+, [^,]+$");
    WEE_CMD("/relay listfull");
    WEE_CHECK_MSG("Clients for relay:");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  [0-9]+/weechat/test \\(connected\\), started on: .+, "
        "last activity: .+, bytes: 0 recv, 0 sent$");
    relay_client_set_status (ptr_client, RELAY_STATUS_DISCONNECTED);
    WEE_CMD("/relay list");
    WEE_CHECK_MSG("No connected client for relay");
    WEE_CMD("/relay listfull");
    WEE_CHECK_MSG("Clients for relay:");
    RECORD_CHECK_MSG_REGEX(
        "core.weechat",
        "^  [0-9]+/weechat/test \\(disconnected\\), started on: .+, "
        "last activity: .+, bytes: 0 recv, 0 sent$");
    relay_client_free (ptr_client);

    /* Delete relays. */
    WEE_CMD("/relay del unix.weechat");
    WEE_CHECK_MSG("relay: relay \"unix.weechat\" (path: " TEST_SOCKET1
                  ") removed");
    POINTERS_EQUAL(NULL, relay_server_search ("unix.weechat"));
    POINTERS_EQUAL(NULL,
                   config_file_search_option (relay_config_file,
                                              relay_config_section_path,
                                              "unix.weechat"));
    WEE_CMD("/relay del unix.api");
    WEE_CHECK_MSG("relay: relay \"unix.api\" (path: " TEST_SOCKET2
                  ") removed");
    POINTERS_EQUAL(NULL, relay_servers);

    /* Up/down without relay buffer: nothing done. */
    WEE_CMD("/relay up");
    RECORD_CHECK_NO_MSG();
    WEE_CMD("/relay down");
    RECORD_CHECK_NO_MSG();

    /* Open/close relay buffer. */
    POINTERS_EQUAL(NULL, relay_buffer);
    WEE_CMD("/relay");
    CHECK(relay_buffer);
    gui_buffer_close (relay_buffer);
    POINTERS_EQUAL(NULL, relay_buffer);

    /* Open/close raw buffer. */
    POINTERS_EQUAL(NULL, relay_raw_buffer);
    WEE_CMD("/relay raw");
    CHECK(relay_raw_buffer);
    gui_buffer_close (relay_raw_buffer);
    POINTERS_EQUAL(NULL, relay_raw_buffer);

    /* Set TLS certificate/key: no path. */
    run_cmd_quiet ("/mute /set relay.network.tls_cert_key \"\"");
    WEE_CMD("/relay tlscertkey");
    WEE_CHECK_MSG_ERROR("relay: no TLS certificate/key found (option "
                        "relay.network.tls_cert_key is empty)");
    run_cmd_quiet ("/mute /unset relay.network.tls_cert_key");
}

/*
 * Test functions:
 *   relay_command_remote
 *   relay_command_display_remote
 */

TEST(RelayCommand, Remote)
{
    struct t_relay_remote *ptr_remote;
    struct t_config_option *ptr_option;

    /* No remotes. */
    WEE_CMD("/remote");
    WEE_CHECK_MSG("No relay remote");
    WEE_CMD("/remote list");
    WEE_CHECK_MSG("No relay remote");
    WEE_CMD("/remote listfull");
    WEE_CHECK_MSG("No relay remote");
    WEE_CMD("/remote list test");
    WEE_CHECK_MSG("No relay remote found with \"test\"");

    /* Errors. */
    WEE_CMD("/remote xxx");
    WEE_CHECK_MSG_ERROR("Error with command \"/remote xxx\" "
                        "(help on command: /help remote)");
    WEE_CMD("/remote add test");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/remote add\" "
                        "(help on command: /help remote)");
    WEE_CMD("/remote add test-1 https://localhost:9000");
    WEE_CHECK_MSG_ERROR("relay: invalid remote relay name: \"test-1\"");
    WEE_CMD("/remote add test ftp://localhost:9000");
    WEE_CHECK_MSG_ERROR("relay: invalid remote relay URL: "
                        "\"ftp://localhost:9000\"");
    WEE_CMD("/remote add test https://localhost:9000 -xxx=1");
    WEE_CHECK_MSG_ERROR("relay: invalid remote relay option: \"-xxx=1\"");
    WEE_CMD("/remote connect");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/remote connect\" "
                        "(help on command: /help remote)");
    WEE_CMD("/remote connect test");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote connect\" command");
    WEE_CMD("/remote reconnect test");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote reconnect\" command");
    WEE_CMD("/remote disconnect test");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote disconnect\" command");
    WEE_CMD("/remote send test {}");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote send\" command");
    WEE_CMD("/remote rename test test2");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote rename\" command");
    WEE_CMD("/remote del test");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" not found for "
                        "\"remote del\" command");
    POINTERS_EQUAL(NULL, relay_remotes);

    /* Add remotes. */
    WEE_CMD("/remote add test https://localhost:9000");
    WEE_CHECK_MSG("Remote relay \"test\" created");
    ptr_remote = relay_remote_search ("test");
    CHECK(ptr_remote);
    STRCMP_EQUAL("https://localhost:9000",
                 CONFIG_STRING(ptr_remote->options[RELAY_REMOTE_OPTION_URL]));
    WEE_CMD("/remote add other http://example.com:9001 -autoconnect=on "
            "-autoreconnect_delay=30 -proxy=myproxy -tls_verify=off "
            "-password=secret -totp_secret=secrettotp");
    WEE_CHECK_MSG("Remote relay \"other\" created");
    ptr_remote = relay_remote_search ("other");
    CHECK(ptr_remote);
    LONGS_EQUAL(1, CONFIG_BOOLEAN(
                    ptr_remote->options[RELAY_REMOTE_OPTION_AUTOCONNECT]));
    LONGS_EQUAL(30, CONFIG_INTEGER(
                    ptr_remote->options[RELAY_REMOTE_OPTION_AUTORECONNECT_DELAY]));
    STRCMP_EQUAL("myproxy", CONFIG_STRING(
                     ptr_remote->options[RELAY_REMOTE_OPTION_PROXY]));
    LONGS_EQUAL(0, CONFIG_BOOLEAN(
                    ptr_remote->options[RELAY_REMOTE_OPTION_TLS_VERIFY]));
    STRCMP_EQUAL("secret", CONFIG_STRING(
                     ptr_remote->options[RELAY_REMOTE_OPTION_PASSWORD]));
    STRCMP_EQUAL("secrettotp", CONFIG_STRING(
                     ptr_remote->options[RELAY_REMOTE_OPTION_TOTP_SECRET]));

    /* Add remote: already exists. */
    WEE_CMD("/remote add test https://localhost:9002");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"test\" already exists");

    /* Replace remote. */
    WEE_CMD("/remote addreplace test https://localhost:9002");
    WEE_CHECK_MSG("Remote relay \"test\" updated");
    ptr_remote = relay_remote_search ("test");
    CHECK(ptr_remote);
    STRCMP_EQUAL("https://localhost:9002",
                 CONFIG_STRING(ptr_remote->options[RELAY_REMOTE_OPTION_URL]));

    /* List remotes. */
    WEE_CMD("/remote");
    WEE_CHECK_MSG("All relay remotes:");
    WEE_CHECK_MSG("  test: https://localhost:9002 [disconnected]");
    WEE_CHECK_MSG("  other: http://example.com:9001 [disconnected]");
    WEE_CMD("/remote list tes");
    WEE_CHECK_MSG("Relay remotes with \"tes\":");
    WEE_CHECK_MSG("  test: https://localhost:9002 [disconnected]");
    LONGS_EQUAL(3, record_count_messages ());
    WEE_CMD("/remote listfull test");
    WEE_CHECK_MSG("  autoconnect. . . . . : off");
    WEE_CHECK_MSG("  tls_verify . . . . . : on");
    WEE_CMD("/remote list xxx");
    WEE_CHECK_MSG("No relay remote found with \"xxx\"");
    WEE_CMD("/remote listfull other");
    WEE_CHECK_MSG("Relay remotes with \"other\":");
    WEE_CHECK_MSG("Remote: other [disconnected]");
    WEE_CHECK_MSG("  url. . . . . . . . . : 'http://example.com:9001'");
    WEE_CHECK_MSG("  autoconnect. . . . . : on");
    WEE_CHECK_MSG("  autoreconnect_delay. : 30");
    WEE_CHECK_MSG("  proxy. . . . . . . . : 'myproxy'");
    WEE_CHECK_MSG("  tls_verify . . . . . : off");
    WEE_CHECK_MSG("  password . . . . . . : 'secret'");
    WEE_CHECK_MSG("  totp_secret. . . . . : 'secrettotp'");

    /* Send: not connected. */
    WEE_CMD("/remote send test");
    WEE_CHECK_MSG_ERROR("Too few arguments for command \"/remote send\" "
                        "(help on command: /help remote)");
    WEE_CMD("/remote send test {}");
    WEE_CHECK_MSG_ERROR("relay: no connection to remote relay \"test\"");

    /* Disconnect: not connected. */
    WEE_CMD("/remote disconnect test");
    RECORD_CHECK_NO_MSG();

    /* Rename remote. */
    WEE_CMD("/remote rename test other");
    WEE_CHECK_MSG_ERROR("relay: remote relay \"other\" already exists for "
                        "\"remote rename\" command");
    WEE_CMD("/remote rename test test-2");
    WEE_CHECK_MSG_ERROR("Error with command \"/remote rename test test-2\" "
                        "(help on command: /help remote)");
    WEE_CMD("/remote rename test test2");
    WEE_CHECK_MSG("relay: remote relay \"test\" has been renamed to "
                  "\"test2\"");
    POINTERS_EQUAL(NULL, relay_remote_search ("test"));
    ptr_remote = relay_remote_search ("test2");
    CHECK(ptr_remote);
    STRCMP_EQUAL("test2.url",
                 ptr_remote->options[RELAY_REMOTE_OPTION_URL]->name);

    /* Delete remotes. */
    WEE_CMD("/remote del test2");
    WEE_CHECK_MSG("relay: remote relay \"test2\" has been deleted");
    POINTERS_EQUAL(NULL, relay_remote_search ("test2"));
    config_file_search_with_string ("relay.remote.test2.url", NULL, NULL,
                                    &ptr_option, NULL);
    POINTERS_EQUAL(NULL, ptr_option);

    /* Delete/replace a connected remote: error. */
    ptr_remote = relay_remote_search ("other");
    CHECK(ptr_remote);
    ptr_remote->status = RELAY_STATUS_CONNECTED;
    WEE_CMD("/remote del other");
    WEE_CHECK_MSG_ERROR("relay: you cannot delete remote relay \"other\" "
                        "because you are connected to. Try "
                        "\"/remote disconnect other\" before.");
    WEE_CMD("/remote addreplace other https://localhost:9000");
    WEE_CHECK_MSG_ERROR("relay: you cannot delete remote relay \"other\" "
                        "because you are connected to. Try "
                        "\"/remote disconnect other\" before.");
    ptr_remote->status = RELAY_STATUS_DISCONNECTED;
    WEE_CMD("/remote del other");
    WEE_CHECK_MSG("relay: remote relay \"other\" has been deleted");
    POINTERS_EQUAL(NULL, relay_remotes);

    /* Toggle command on a buffer without remote: nothing done. */
    WEE_CMD("/remote togglecmd");
    RECORD_CHECK_NO_MSG();
}
