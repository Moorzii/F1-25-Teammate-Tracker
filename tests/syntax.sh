#!/bin/sh
# Syntax-check the addon against the Swofty SDK on Linux. The SDK's record.hpp needs libc++ (zig has it,
# this container doesn't), so it is left out of a scratch copy; windows.h is a small stub.
set -e
cd "$(dirname "$0")/.."
SDK=native/include
rm -rf build/sdk && mkdir -p build && cp -r "$SDK" build/sdk && rm -f build/sdk/swofty/record.hpp
for FLAVOUR in -DTT_TEST_BUILD -DTT_RELEASE_BUILD; do
clang++ -std=c++2b -fsyntax-only -D_WIN32 $FLAVOUR -fdeclspec -Wno-ignored-attributes -Wall -Wextra -Werror -Itests/stub -Ibuild/sdk -Inative/src native/src/teammate_tracker.cpp
done
echo "syntax ok (test and release builds)"
