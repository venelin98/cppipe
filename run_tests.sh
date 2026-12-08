#!/bin/sh
set -e

# Test cppipe functions - it exits non-zero if any check fails
test/functions_test.cppipe

# Test on a C file
cppipe test/c_file.c

# Test the cppipe command
./test/command_line_test.sh

# Test that it compiles only when it has to
./test/recompile_test.sh

echo ALL TESTS PASSED
