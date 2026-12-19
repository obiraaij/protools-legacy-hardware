#!/bin/sh
# Build the shim and start native Pro Tools with it.
#
# Why it is started exactly like this:
#   open         goes through Launch Services. Starting the binary straight from a shell makes
#                macOS treat the terminal as the responsible app, and Pro Tools then has no
#                access to Documents or the microphone.
#   env -i       open passes the shell's environment on to Pro Tools. With LANG=nl_NL.UTF-8
#                mine choked on a decimal comma ("0,000000") during startup.
#   --arch arm64 overrides "Open using Rosetta" in Finder. The shim is arm64 only.
set -e
cd "$(dirname "$0")"
clang -arch arm64 -dynamiclib -Wall -o rosetta_shim.dylib rosetta_shim.c
exec env -i /usr/bin/open --arch arm64 -a "Pro Tools" --env DYLD_INSERT_LIBRARIES="$PWD/rosetta_shim.dylib"
