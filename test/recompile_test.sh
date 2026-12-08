#!/bin/sh
set -e

# Test that cppipe compiles only when it has to
# The source, its header and the cache go in a temp dir so we know where the
# binary is and don't touch the cache of the user


# mktemp needs the template on BSDs, it's not optional as in GNU coreutils
dir=$(mktemp -d "${TMPDIR:-/tmp}/cppipe.XXXXXX")
trap 'rm -rf "$dir"' EXIT INT TERM

mkdir "$dir/cache" "$dir/src"
export XDG_CACHE_HOME="$dir/cache"

cd "$dir/src"
src=$(pwd -P)
bin="$dir/cache/cppipe$src/src.cpp"

echo '#define ANSWER 1' > h.h
echo '#include "h.h"
#include <cstdio>
int main(){ printf("%d", ANSWER); }' > src.cpp

check()
{
    if ! [ "$1" = "$2" ]
    then
        echo "Recompile test failed: EXPECTED $2, got $1"
        exit 1
    fi
}

# Built and ran, the header is found next to the src, not next to the cwd
check "$(cppipe src.cpp)" 1

# Nothing has changed - the bin must not be rebuilt
touch marker
cppipe src.cpp > /dev/null
if [ -n "$(find "$bin" -newer marker)" ]
then
    echo "Recompile test failed: unchanged src recompiled"
    exit 1
fi

# The header changed - it must be rebuilt
echo '#define ANSWER 2' > h.h
sleep 1
touch marker
check "$(cppipe src.cpp)" 2
if [ -z "$(find "$bin" -newer marker)" ]
then
    echo "Recompile test failed: changed header didn't recompile"
    exit 1
fi

# Touched but the same content - no rebuild, the preprocessed src is compared
touch h.h
touch marker
check "$(cppipe src.cpp)" 2
if [ -n "$(find "$bin" -newer marker)" ]
then
    echo "Recompile test failed: same content recompiled"
    exit 1
fi

# Different options build a different bin even though no file changed
sleep 1
touch marker
cppipe -DEXTRA_OPTION=1 src.cpp > /dev/null
if [ -z "$(find "$bin" -newer marker)" ]
then
    echo "Recompile test failed: different options didn't recompile"
    exit 1
fi

# An option before the src has to reach the src as well: the preprocessor is
# the step where macros are still macros, the compile gets an already
# preprocessed file
echo '#include <cstdio>
int main()
{
#ifdef EXTRA_OPTION
	printf("option");
#else
	printf("plain");
#endif
}' > opt.cpp
check "$(cppipe -DEXTRA_OPTION=1 opt.cpp)" option
check "$(cppipe opt.cpp)" plain

# A header change rebuilds even though the src itself is older than the bin
echo '#define ANSWER 3' > h.h
check "$(cppipe src.cpp)" 3

# A header that is a symlink is followed like a regular file
echo '#define ANSWER 4' > sym_target.h
ln -s sym_target.h sym.h
printf '#include "sym.h"\n#include <cstdio>\nint main(){ printf("%%d", ANSWER); }\n' > sym.cpp
check "$(cppipe sym.cpp)" 4

# Changing the target of the symlink rebuilds
sleep 1
echo '#define ANSWER 5' > sym_target.h
check "$(cppipe sym.cpp)" 5

# ...while an unchanged run still doesn't rebuild
touch marker
check "$(cppipe sym.cpp)" 5
if [ -n "$(find "$dir/cache/cppipe$src/sym.cpp" -newer marker)" ]
then
    echo "Recompile test failed: unchanged symlink recompiled"
    exit 1
fi

# A src that doesn't compile must not leave a stale bin to run
rm h.h
if cppipe src.cpp > /dev/null 2>&1
then
    echo "Recompile test failed: a broken src ran the old bin"
    exit 1
fi
if [ -e "$bin" ]
then
    echo "Recompile test failed: the stale bin was kept"
    exit 1
fi

echo Recompile test OK!
