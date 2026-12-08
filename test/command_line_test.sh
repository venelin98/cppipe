#!/bin/sh
set -e

export CPPIPEPATH="/:test::/usr"

# The src is found through CPPIPEPATH
cppipe c_file.c > /dev/null

# Anything that doesn't begin with '-' is the src, so a directory can be
# mistaken for one. It has to be reported, not read
if cppipe /tmp > /dev/null 2>&1
then
    echo "Command line test failed: a directory was taken as a src"
    exit 1
fi
if ! cppipe /tmp 2>&1 | grep -q 'not a source file'
then
    echo "Command line test failed: no message for a directory"
    exit 1
fi

# Same for a src that isn't there at all
if cppipe no_such_src.cpp > /dev/null 2>&1
then
    echo "Command line test failed: a missing src was accepted"
    exit 1
fi

echo Command line test: OK!
