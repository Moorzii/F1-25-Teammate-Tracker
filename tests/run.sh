#!/bin/sh
set -e
cd "$(dirname "$0")/.."
mkdir -p build
clang++ -std=c++2b -Wall -Wextra -Werror -Inative/src tests/logic_test.cpp -o build/logic_test
build/logic_test
