#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
flags=(-std=c++11 -O1 -g -Wall -Wextra -Wpedantic)
if [[ ${SANITIZE:-1} == 1 ]]; then flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie); fi
for test in http json rate_limit websocket oauth malformed; do
 "${CXX:-g++}" "${flags[@]}" "tests/${test}_test.cpp" -o "build/tests/${test}-test"
 "build/tests/${test}-test"
done
