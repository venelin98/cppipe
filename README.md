cppipe - C Plus Pipe
====================
cppipe is a utility for Linux that allows you to use C/C++ programs as scripts.  
It also offers a shell like syntax for seamless command execution

In this way your scripts can benefit from increased control and speed, while
maintaining a lot of the potential for simple command call syntax.

C/C++ programs are cached and only recompiled if needed.


The idea
--------
People often avoid C++ and resort to scripting languages like Python or shell,
not because they offer a better syntax for the task at hand, but because
execution is easier.

Having an executable separate from the source file (like in C/C++) introduces
overhead when these files are modified. Confusion can also arise as to which
source file was used to produce this executable.

cppipe solves this - Python like source file execution, without sacrificing
performance.


Installation
------------
curl -fsSL https://gitlab.com/venelin98/cppipe/raw/master/install.sh | sudo sh

Running a C/C++ source file
---------------------------
cppipe PATH_TO_SRC [ARGUMENTS_FOR_YOUR_PROGRAM]...

PATH_TO_SRC is looked up in the current directory first, then in every
directory of CPPIPEPATH (see below). Everything after the source file goes to
your program, not to cppipe. Arguments before the source file that start with
'-' and are not one of the options below are passed on to the compiler:

    cppipe -O0 file.cpp

A `.c` file is compiled with CC ("cc"), everything else with CXX ("c++") and is
treated as C++ (gcc -xc++), so `.cpp`, `.cppipe` and extension-less files all
work.


Options
-------
-g   Debug: compile with the DEBUG_FLAGS from config.h, keep asserts
     enabled (no -DNDEBUG) and start the program under gdb --args.

-n   Don't run: compile and cache the binary, then exit.

--options=[OPTION,]...
     Comma separated options, as if they were passed to cppipe. A shebang
     line can only carry one argument, this way several options fit in one:
     #!/usr/local/bin/cppipe --options=-O1,-lssl,-DDEFINE

--help  Usage and the list above, as printed by the binary itself.

Options may be combined and must come before the source file.


CPPIPEPATH
----------
A variable just like PATH and PYTHONPATH: a ':' separated list of directories
where cppipe searches for the source file if it isn't in the current directory.

    export CPPIPEPATH="$HOME/bin/cpp:/opt/scripts"
    cppipe backup.cpp          # found in $HOME/bin/cpp


Executable scripts (#!)
-----------------------
cppipe ignores a leading '#!' line, so a source file can be made directly
executable:

    #!/usr/local/bin/cppipe
    int main(int argc, char** argv) { /* ... */ }

    chmod +x script.cpp
    ./script.cpp arg1 arg2
    

One file, standalone or included
--------------------------------
cppipe offers an analogue to Python's `if __name__ == "__main__"`:

    #!/usr/local/bin/cppipe
    #include <sys/stat.h>

    void rc_local()
    {
        // Any user can sleep/hibernate
        chmod("/sys/power/state",
              S_IRUSR|S_IWUSR|S_IRGRP|S_IWGRP|S_IROTH|S_IWOTH);
    }

    #if __INCLUDE_LEVEL__ == 0
    int main(){ rc_local(); }
    #endif

As /etc/rc.local it runs main() of its own; a bigger script with a main() of
its own pulls the same file in and uses the function:

    #include "rc.local"

    int main()
    {
        rc_local();
        // ... the rest of the boot script
    }


Is it fast?
-----------
An unchanged run costs a handful of stat() calls. Measured on one machine,
three different include graphs:

    cppipe hello.cpp   (<cstdio>)               0.0016 s
    cppipe mid.cpp     (3 std headers)          0.0028 s
    cppipe big.cpp     (<bits/stdc++.h>)        0.0038 s

    the cached binary, run directly              0.0005 s
    (for reference: sh -c true)                  0.0006 s
    (for reference: java -version, JVM alone)     0.035 s
    (for reference: python3 hello.py)             0.230 s
    (for reference: java Hello.java)              0.430 s

Java is the interesting reference, because it has the same "just run the file"
mode: `java Hello.java` compiles the source in memory and runs it, and throws
the result away when the process exits, so every run pays the compilation
again. The JVM alone is 0.035 s, the rest of that 0.43 s is compiling and
loading the class - on every run.

The checks only run when something was touched, and then the compile itself is
what costs:

    edit the source, big.cpp                    0.36 s
    edit the source, hello.cpp                  0.07 s
    edit a header the source includes           0.12 s
    the run right after any of those            0.005 s
    first ever run of big.cpp, nothing cached   0.83 s

Compare that with the 2.2 s a bare "g++ -O2 -s -fwhole-program -march=native
big.cpp" takes for the same file - cppipe pays that once, on the run that
needs it.


Compared to interpreters and JIT
--------------------------------
Interpreters re-read and re-dispatch the source on every start, and that work
is never reused. A JIT does compile, but while the program is already running:
it warms up, and a short lived script is over before the warm-up pays off.

cppipe compiles ahead of time, once, fully optimized for the exact CPU, and
keeps the result in the cache. From the second run on your script is native
code that starts in a few milliseconds, with no interpreter and no warm-up
between it and the kernel.

Why the cached binary beats a JIT, what the bytecode caches of the
interpreters and the code caches of the VMs actually save, and how cppipe is
configured to get there - see docs/how_it_works.md.


Testing
-------
    ./run_tests.sh

Runs the library test (test/functions_test.cppipe, 58 OK lines expected), a C
source file (test/c_file.c), test/command_line_test.sh, which exercises
CPPIPEPATH by resolving c_file.c from test/, and test/recompile_test.sh, which
copies the fixture files of test/recompile/ into a temporary directory with a
cache of its own, and checks when cppipe rebuilds: not on a plain run and not
when a header was only touched, but when the content of a header, an option or
the compiler changes.


Documentation
-------------
docs/how_it_works.md - the pipeline, the recompile checks, the cache, the
compiler settings and the comparison with JITs.  
The library headers document the functions. cppipe --help prints the options.


Source
------
https://gitlab.com/venelin98/cppipe


License
-------
GNU GPL v2, see LICENSE


Contact
-------
For questions and feedback e-mail me at venelin98@abv.bg


Webpage with more info
----------------------
https://vene.volconst.com/en/cppipe
