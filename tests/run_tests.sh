#!/bin/sh
# Unit tests that run on Linux (gcc, OpenSSL development files). The protocol and updater logic is the same source the
# Windows builds compile; only the cryptography backend differs (OpenSSL here, Windows CNG in the builds).
# The Windows side is covered by the test launcher: copy it into a scratch folder as "KOF XIII UpdTest.exe" (see BUILD.md).
set -e
cd "$(dirname "$0")"
F="-O2 -Wall -Wno-unused-function -Wno-deprecated-declarations -fsanitize=address,undefined"
gcc $F test_sec.c    -o /tmp/spk_test_sec    -lcrypto && /tmp/spk_test_sec
gcc $F test_upd.c    -o /tmp/spk_test_upd    -lcrypto && /tmp/spk_test_upd
gcc $F test_report.c -o /tmp/spk_test_report          && /tmp/spk_test_report
gcc $F -w test_lang.c -o /tmp/spk_test_lang              && /tmp/spk_test_lang     # launcher translations: every text in all 8 languages, same % fields, valid UTF-8
# the rollback library harness needs the GGPO sources (not in this repository): GGPO=<folder> tests/run_tests.sh
if [ -n "$GGPO" ]; then ./build_ggpo_test.sh "$GGPO"; /tmp/spk_test_ggpo 300; fi
