<!--
SPDX-FileCopyrightText: 2026 Sébastien Helleu <flashcode@flashtux.org>

SPDX-License-Identifier: GPL-3.0-or-later
-->

# libotr

This directory contains the library of the Off-the-Record (OTR) Messaging
Library and Toolkit, used by the OTR plugin and built statically into it.

## Origin

- Project: <https://otr.cypherpunks.ca/>
- Version: 4.1.1 (2016-03-09)
- Source: <https://otr.cypherpunks.ca/libotr-4.1.1.tar.gz>
- SHA-256: `8b3b182424251067a952fb4e6c7b95a21e644fbb27fbd5f8af2b2ed87ca419f5`
  (same as `libotr_4.1.1.orig.tar.gz` in Debian)

Only the library sources are included (directory `src/` of the tarball,
without `tests.c`), with files `AUTHORS`, `COPYING.LIB`, `NEWS` and `README`
(documentation of the library API).
The toolkit, the test suite and the build system are not included.

## License

The library is licensed under the GNU Lesser General Public License,
version 2.1 only (see file `COPYING.LIB`).

The file `b64.c` is also based on code licensed under the MIT license
(see the header of this file).

## Local changes

Each modified file has a notice in its header with the date and a
summary of the changes (as required by section 2a of the LGPL 2.1).

Changes:

- Fix compiler warnings:
  - remove unused constant `DH1536_MOD_LEN_BYTES` (`dh.c`)
  - mark unused parameters and variables with `(void)` (`auth.c`, `mem.c`,
    `message.c`, `sm.c`)
  - declare as `const` the pointers returned by `strstr` and `strchr` on a
    `const` string (`b64.c`, `message.c`, `proto.c`).
