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
git clone https://gitlab.com/venelin98/cppipe.git  
cd cppipe  
sudo ./install.sh


How to execute a C/C++ source file
----------------------------------
cppipe PATH_TO_SRC [ARGUMENTS_FOR_YOUR_PROGRAM]...


Example
-------
You can see an example of the command call syntax in test/functions_test.cppipe


Webpage with more info
----------------------
https://vene.volconst.com/en/cppipe
