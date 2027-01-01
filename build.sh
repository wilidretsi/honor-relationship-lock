#!/bin/bash
# Usage: build.sh <VISE sdk/include folder> <output.asi> [-DEDICION_ES for the Spanish edition]
# Needs g++-mingw-w64-x86-64.
set -e; D=$(cd "$(dirname "$0")"; pwd)
x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -Wall -Wextra -Werror -shared -static -s -I"$1" "$D/src/honor_relationship_lock.cpp" -o "$2" "${@:3}"
