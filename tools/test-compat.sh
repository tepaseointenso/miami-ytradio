#!/bin/bash
# Host-only tests. No PS5 payload ELF is executed.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g tests/test_ownload.c -o build/test-ownload
build/test-ownload
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g tests/test_nanodns.c -o build/test-nanodns
build/test-nanodns
python3 tests/test_patch_install.py
python3 tests/test_dns_mode.py
python3 tests/test_network_settings.py
if command -v node >/dev/null 2>&1; then
  node tests/test_web_ui.cjs
else
  echo "UI test not run here: run node tests/test_web_ui.cjs where Node.js is installed."
fi
