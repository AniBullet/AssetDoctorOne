#!/usr/bin/env bash
# Naming core tests. Needs only a C++17 compiler, no Unreal Engine.
set -euo pipefail
cd "$(dirname "$0")"
OUT="$(mktemp -d)"
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror NameSolverTests.cpp -o "$OUT/naming_tests"
"$OUT/naming_tests"
