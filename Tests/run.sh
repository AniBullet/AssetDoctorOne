#!/usr/bin/env bash
# Core tests (naming, path, texture rules). Needs only a C++17 compiler, no Unreal Engine.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror CoreTests.cpp -o "$OUT/core_tests"
"$OUT/core_tests"
