#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <string_view>
#include <optional>

#include <unistd.h>
#include "commands.hpp"
#include "../config.h"

using namespace std;
namespace fs = std::filesystem;

enum SrcType
{
	C,
	CPP
};

namespace
{

// process the args until the src file arg is found, return its index
int parse_args_until_src(int argc, char* argv[]);

// whether the path is a file to compile: not a directory, not missing
bool is_src_file(const fs::path& file);

// find the source file to run, if it doesn't exist, exit program
fs::path find_path_to_src(string_view src_file);

// find the path of the cache for the given src directory
fs::path get_cache_dir_path(const fs::path& src_dir);

// read the whole file, "" if it's not there
string read_whole(const fs::path& file);

// preprocess the src file, compare and overwrite the result to the previous version
// return whether there was a difference
bool preprocess_and_compare();

// read dep_file, return whether all the files the last build used are unchanged
bool deps_unchanged();

// return whether the file was last changed before the files were last checked
bool file_older(const fs::path& file, const fs::file_time_type& checked_time);

// what the bin is built with (compiler + options)
string build_info();
void write_build_info();

// only recompile if changes are present
void compile_src_file();

void print_usage();

SrcType find_src_type(string_view path);

const char DEBUG_PREFIX[] = "__DBG";

// Context
fs::path src_file;
fs::path src_dir;
SrcType src_type;
fs::path cache_dir;
fs::path preprocessed_file;
fs::path bin;   // cache bins to avoid recompiles
fs::path dep_file;   // the files the last build used, written by the compiler
fs::path info_file;  // the compiler and options the last build used

// Options
bool debug = false;
// Just compile, don't run
bool dont_run = false;
vector<string> additional_compiler_args;

}

int main(int argc, char* argv[])
{
	int src_arg = parse_args_until_src(argc, argv);

	// Init context
	src_file = find_path_to_src( argv[src_arg] );
	src_type = find_src_type( argv[src_arg] );
	src_dir = fs::canonical(src_file).parent_path();
	cache_dir = get_cache_dir_path(src_dir);

	preprocessed_file = cache_dir / (debug ? DEBUG_PREFIX : "") += src_file.stem()
		+= (src_type == SrcType::C ? ".i" : ".ii");

	bin = cache_dir / (debug ? DEBUG_PREFIX : "") += src_file.filename();
	dep_file = cache_dir / (debug ? DEBUG_PREFIX : "") += src_file.stem() += ".d";
	info_file = cache_dir / (debug ? DEBUG_PREFIX : "") += src_file.stem() += ".info";

	// Compile the src
	compile_src_file();

	// Run the src file without forking
	if(dont_run)
		return 0;

	Cmd run;
	if(debug)			   // debug it with gdb
	{
		run += "gdb";
		run += "--args";
	}

	run += bin;
	for(int i = src_arg+1; i < argc; ++i)
		run += argv[i];

	exec(run);
}

namespace
{

int parse_args_until_src(int argc, char* argv[])
{
	if(argc < 2)
	{
		print_usage();
		exit(1);
	}

	int src_arg = 0;
	for(int i = 1; i < argc; ++i)
	{
		string_view arg( argv[i] );
		if( arg ==  "--help" )
		{
			print_usage();
			cout << "Compile and run C/C++ source FILE\n"
				"Pass the ARGUMENT to the compiled binary\n"
				"The binaries are cached and recompiled only if the source or it's headers have changed\n\n"
				"Options:\n"
				"-g debug the binary, asserts are also enabled\n"
				"-n don't run, just compile the file without running it\n"
				"--options=[option,]...  comma separated options, as if they were passed to cppipe\n\n"

				"Any other argument that begins with '-' is passed to the compiler e.g.:\n"
				"    cppipe -O0 file.cpp\n\n"

				"Environment variables:\n"
				"CPPIPEPATH - ':'-separated list of directories to prepend to the FILE search path\n";
			exit(0);
		}
		else if( arg == "-g" )
		{
			debug = true;
		}
		else if( arg == "-n" )
		{
			dont_run = true;
		}
		else if( arg.substr(0, 10) == "--options=" )
		{
			// , separated options, as if they were passed to cppipe - shebangs
			// can only carry one argument, this way several options fit in one:
			// #!/usr/local/bin/cppipe --options=-O1,-lssl,-DDEFINE
			string_view options = arg.substr(10);
			for(size_t begin = 0; begin <= options.size(); )
			{
				size_t end = options.find(',', begin);
				if(end == string_view::npos)
					end = options.size();

				string_view opt = options.substr(begin, end - begin);
				begin = end + 1;

				if(opt.empty())
					continue;
				if(opt == "-g")
					debug = true;
				else if(opt == "-n")
					dont_run = true;
				else
					additional_compiler_args.emplace_back(opt);
			}
		}
		else if( !arg.empty() && arg[0] == '-') // if it's an unknown option pass it to the compiler
		{
			additional_compiler_args.push_back(argv[i]);
		}
		else		// Then treat it as the src_arg
		{
			src_arg = i;
			break;
		}
	}

	if( !src_arg )
	{
		print_usage();
		exit(1);
	}

	return src_arg;
}

// is_regular_file, not exists: a directory answers to exists() too and would
// be read as a source below. The ec overload, the bare one throws - one
// unreadable directory in CPPIPEPATH would abort
bool is_src_file(const fs::path& file)
{
	error_code ec;
	return fs::is_regular_file(file, ec);
}

fs::path find_path_to_src(string_view src_file)
{
	if(is_src_file(src_file))	// Found relative to CWD
	{
		return src_file;
	}

	// Search files on CPPIPEPATH
	const char* cppipepath_var = getenv("CPPIPEPATH");
	if(cppipepath_var)	// is set
	{
		const string_view cppipepath = cppipepath_var;
		for(size_t begin = 0, end = cppipepath.find(':');
		    end != string::npos;
		    begin = end+1, end = cppipepath.find(':', begin) )
		{
			const fs::path path_entry = cppipepath.substr(begin, end - begin);

			if( fs::path p = path_entry / src_file; is_src_file(p) )
			{
				return p;
			}
		}
	}

	// Couldn't find the src
	if(error_code ec; fs::exists(src_file, ec))	// a directory was skipped above
		cerr << "File: " << src_file << " is not a source file\n";
	else
		cerr << "File: " << src_file << " doesn't exist\n";
	exit(1);
}

fs::path get_cache_dir_path(const fs::path& src_dir)
{
	fs::path cache_dir;
	if(char* XDG_CACHE = getenv("XDG_CACHE_HOME"))
	{
		cache_dir = XDG_CACHE;
		cache_dir /= "cppipe";
	}
	else if(char* HOME = getenv("HOME"))
	{
		cache_dir = HOME;
		cache_dir /= ".cache/cppipe";
	}
	else
	{
		// /var/cache is the only cache a cron job, an init script or
		// a systemd unit has: those run with no HOME
		cache_dir = "/var/cache/cppipe";
	}
	cache_dir += src_dir;
	error_code ec;
	fs::create_directories(cache_dir, ec);
	if(ec)
	{
		cerr << "Cannot create cache dir: " << cache_dir << " " << ec.message() << "\n";
		exit(1);
	}

	// owner_all, not what the umask gives: the cache holds the preprocessed src,
	// which with the usual umask of 022 would be world readable, and whoever can
	// write a cache dir can hand us a bin to run or a .ii to write through.
	fs::permissions(cache_dir, fs::perms::owner_all, fs::perm_options::replace, ec);
	if(ec)
	{
		cerr << "Cannot make " << cache_dir << " owner only: " << ec.message() << "\n";
		exit(1);
	}
	return cache_dir;
}

string read_whole(const fs::path& file)
{
	// The size up front, not from tellg(): a directory or a special file has no
	// end position, tellg() gives -1 and a string of -1 characters aborts
	error_code ec;
	const auto size = fs::file_size(file, ec);
	if(ec)
		return "";

	string content(size, '\0');
	ifstream in(file, ios::binary);
	if( !in )
		return "";

	in.read(&content[0], content.size());
	return content;
}

bool preprocess_and_compare()
{
	Cmd preprocess(
		src_type == SrcType::C ? CC : CXX,
		"-E",		// preprocess only
		#ifdef __OpenBSD__
		"-I/usr/local/include", // not included by default on OpenBSD
		#endif
		"-MD",		        // write the headers the src uses
		"-MF", dep_file,	// ...into dep_file, by default the file name is
					// taken from the output file, and we have none
		"-iquote", src_dir	// "quoted" includes are found relative to the src,
					// the src comes in on stdin so the compiler can't know
		);

	// Add preprocessor flags
	if(src_type == SrcType::C)
	{
		preprocess.append_args({ CFLAGS });
	}
	else
	{
		preprocess.append_args({ CXXFLAGS });
		preprocess += "-xc++"; // treat the file as a .cpp
	}

	if(!debug)
		preprocess +=  "-DNDEBUG";

	// Extra arguments for the compiler go to both steps: -D, -U, -I and friends can only reach
	// the source here, this is the last point where macros are still macros,
	// the compile below works on the already preprocessed file.
	for(string arg: additional_compiler_args)
		preprocess += arg;

	// Read source from stdin
	preprocess += "-";

	// THIS IS THE RIGHT WAY BUT CURRENTLY PRODUCES A GCC WARNING
	// File to preprocess
	// fd_t src = open(src_file.c_str(), O_RDONLY);

	// If it begins with #! skip the first line
	// char buf[128];
	// int read_count = read(src, &buf, 128);
	// if(read_count > 1 && buf[0] == '#' && buf[1] == '!')
	// {
	// 	int newline = 0;
	// 	while(buf[newline] != '\n') // out of bounds
	// 		++newline;

	// 	lseek(src, newline, SEEK_SET);
	// }
	// else
	// 	lseek(src, 0, SEEK_SET);

	// Start preprocessing, give the source FD to gcc
	// Proc preprocessing = detachRedirOut(preprocess < src);
	// close(preprocessing.in);

	Proc preprocessing = detachRedirInOut(preprocess);

	// Read src file
	string src = read_whole(src_file);

	// If it begins with #! skip the first line
	const char* p = src.data();
	if(src.size() > 1 && src[0] == '#' && src[1] == '!')
		while(*p != '\n')
			++p;

	write(preprocessing.in, p, src.size() - (p - src.data()));
	close(preprocessing.in);

	// Result of preprocessing as string
	string new_pp = read_to_end(preprocessing.out);

	// TODO: decide what to do here, #! causes inevitavble non-fatal errors
	// maybe warn that preproccessing failed
	// if( !wait(preprocessing) )   // preprocessing failed
	// exit(1);

	// Compare new preprocessed output to the previous
	if( new_pp == read_whole(preprocessed_file) )
		return false;

	ofstream pp_file(preprocessed_file);
	pp_file << new_pp;
	return true;
}

void compile_src_file()
{
	// A different compiler or different options change the bin
	bool info_changed = read_whole(info_file) != build_info();
	
	// No changes - don't compile
	if( !info_changed && fs::exists(bin) && deps_unchanged() )
		return;

	bool file_changed = preprocess_and_compare();

	// Only compile if the source is newer then the bin
	if(file_changed || info_changed || !fs::exists(bin))
	{
		Cmd compile(
			src_type == SrcType::C ? CC : CXX,
			preprocessed_file,
			"-o", bin
			);


		if(src_type == SrcType::C)
			compile.append_args({ CFLAGS });
		else
			compile.append_args({ CXXFLAGS });


		// Remap the debug source file since we compile from stdin
		string debug_remap = "-fdebug-prefix-map=<stdin>=" + src_file.string();
		if(debug)
			compile.append_args({ DEBUG_FLAGS, debug_remap });
		else
			compile.append_args({ RELEASE_FLAGS });

		for(string arg: additional_compiler_args)
			compile += arg;

		if( !compile() )	 // if failed to compile
		{
			fs::remove(bin);
			exit(1);
		}

		// Remember what the bin was built with
		write_build_info();
	}
}

bool deps_unchanged()
{
	if( !fs::exists(dep_file) )
		return false;

	error_code ec;
	// dep_file is rewritten each time the src is preprocessed, so its stamp is
	// the moment all the files in it were last checked
	fs::file_time_type checked_time = fs::last_write_time(dep_file, ec);
	if(ec)	// Doesn't exist - rebuild 
		return false;

	// It's only a list of paths, read the whole thing
	const string content = read_whole(dep_file);

	// The dep file is in make format "target: files". The target is what the
	// compiler makes of an output name, we give it none, so it's '-' or '-.o'.
	size_t i = content.find(':');
	if(i == string::npos)
		return false;

	// Check if source changed
	if( !file_older(src_file, checked_time) )
		return false;

	// Check if headers changed
	string dep;
	for(++i; i <= content.size(); ++i)
	{
		char c = i < content.size() ? content[i] : '\n';	// end the last dep

		if(c == '\\' && i+1 < content.size())	// an escaped space or a continuation
		{
			++i;
			if(content[i] != '\n')
				dep += content[i];
			continue;
		}

		if(c != ' ' && c != '\t' && c != '\n')
		{
			dep += c;
			continue;
		}

		if( !dep.empty() )
		{
			if( !file_older(dep, checked_time) )
				return false;
			dep.clear();
		}
	}

	return true;
}

bool file_older(const fs::path& file, const fs::file_time_type& checked_time)
{
	error_code ec;
	fs::file_time_type write_time = fs::last_write_time(file, ec);
	return !ec && write_time <= checked_time;	// a file that doesn't exist is considered newer
}

string build_info()
{
	// Record the compiler
	string info(src_type == SrcType::C ? CC : CXX);
	info += '\n';

	// Record the flags
	if(src_type == SrcType::C)
		for(const char* opt: { CFLAGS }) info += string(opt) += '\n';
	else
		for(const char* opt: { CXXFLAGS }) info += string(opt) += '\n';

	if(debug)
		for(const char* opt: { DEBUG_FLAGS }) info += string(opt) += '\n';
	else
		for(const char* opt: { RELEASE_FLAGS }) info += string(opt) += '\n';

	for(string arg: additional_compiler_args)
		info += arg + '\n';

	return info;
}

void write_build_info()
{
	ofstream(info_file) << build_info();
}

void print_usage()
{
	cout << "Usage: cppipe [OPTION]... FILE [ARGUMENT]...\n";
}

SrcType find_src_type(const string_view p)
{
	size_t end = p.size() - 1;

	// if(p.size() > 4 && p[end-3] == '.' && p[end-2] == 'c' && p[end-1] == 'p' && p[end] == 'p')
	// {
	// 	src_type = SrcType::CPP
	// }

	if( p.size() > 2 && p[end-1] == '.' && p[end] == 'c' )
	{
		return SrcType::C;
	}
	else			// treat it as cpp
	{
		return SrcType::CPP;
	}
}

}
