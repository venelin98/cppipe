#!/bin/sh
# Install cppipe
#
# Environment overrides:
#   PREFIX  install prefix   (default /usr/local)
set -e

PREFIX=${PREFIX:-/usr/local}

script_dir=$(dirname "$0")

if [ -f "$script_dir/src/cppipe.cpp" ]; then
	# Running from a checkout: install the local tree
	src="$script_dir/src"
else
	# Piped through curl: fetch the source archive and build it
	tmp=$(mktemp -d)
	trap 'rm -rf "$tmp"' EXIT
	curl -fsSL "https://gitlab.com/venelin98/cppipe/-/archive/master/cppipe-master.tar.gz" -o "$tmp/src.tar.gz"
	tar -xzf "$tmp/src.tar.gz" -C "$tmp"
	cpp=$(find "$tmp" -type f -name cppipe.cpp -path '*/src/*' | head -1)
	if [ -z "$cpp" ]; then
		echo "No cppipe source found in the archive" >&2
		exit 1
	fi
	src=$(dirname "$cpp")
fi

cd "$src"

# Compile cppipe
options="-std=c++17 -O2 -fwhole-program -march=native -DNDEBUG -Wall -Wextra -Wno-parentheses -Wno-unused-result -s -pipe"
c++ -o cppipe $options cppipe.cpp
chmod 755 cppipe
mkdir -p "$PREFIX/bin"
mv cppipe "$PREFIX/bin"

# Install headers
mkdir -p -m755 "$PREFIX/include/cppipe"
cp commands.hpp commands.inl childProcess.hpp childProcess.inl "$PREFIX/include/cppipe"
chmod 644 "$PREFIX/include/cppipe"/*
