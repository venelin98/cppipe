#include <cstring>
#include <iostream>
#include <system_error>
#include <assert.h>
#include <limits.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "commands.hpp"
#include "childProcess.hpp"

namespace _cppipe
{
	enum constants: int32_t
	{
		FILE_PERMISIONS = S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH
	};

	inline fd_t open_or_throw(std::string file, int32_t flags)
	{
		fd_t fd = open(file.c_str(), flags, FILE_PERMISIONS);
		if(fd == -1)
			throw std::system_error(errno, std::generic_category(), "open " + file);
		return fd;
	}
}

template<typename... Args>
inline Cmd::Cmd(Args... args)
	: Cmd({ args... })
{
}

inline Cmd::Cmd(std::initializer_list<std::string> args)
{
	this->args.reserve(args.size());
	for(std::string arg: args)
		this->args.push_back(arg);
}

inline DeadProc Cmd::operator()(fd_t in, fd_t out, fd_t err) const
{
	Proc p = createProcess(args, in, out, err);
	return wait(p);
}

inline void Cmd::append_args(std::initializer_list<std::string> args)
{
	this->args.reserve(this->args.size() + args.size());
	for(std::string arg: args)
		this->args.push_back(arg);
}

inline Cmd Cmd::operator+(std::string arg)
{
	Cmd result(*this);
	result.args.push_back(std::move(arg));
	return result;
}

inline Cmd& Cmd::operator+=(std::string arg)
{
	args.push_back(std::move(arg));
	return *this;
}

inline PendingCmd::PendingCmd(std::initializer_list<std::string> cmd_args)
	: cmd(cmd_args)
	, in(0)
	, out(1)
	, err(2)
{}

inline PendingCmd::PendingCmd(Cmd origin, fd_t in, fd_t out, fd_t err)
	: cmd(std::move(origin))
	, in(in)
	, out(out)
	, err(err)
{}

inline PendingCmd::~PendingCmd()
{
	if(!execed_)
		cmd(in, out, err);
}

inline DeadProc PendingCmd::operator()()
{
	assert(!execed_ && "Executed command twice");
	execed_ = true;
	return cmd(in, out, err);
}

inline void PendingCmd::cancel()
{
	execed_ = true;
}

inline std::string $(const PendingCmd& c)
{
	Proc p = detachRedirOut(c);

	std::string output = read_to_end(p.out);

	// Remove trailing newlines
	int i = output.size() - 1;
	while(i >= 0 && output[i] == '\n')
		--i;

	// erase the newlines
	output.erase(i+1, -1); 	// till the end

	return output;
}

std::string read_to_end(fd_t fd)
{
	// write to the string directly, todo: find a better way
	std::string output;

	int read_count;
	int i = 0;
	do
	{
		output.resize(output.size() + PIPE_BUF);   // todo: check if we are overallocating

		read_count = read(fd, &output[i], PIPE_BUF);  // todo: check errno
		if(read_count > 0)
			i += read_count;
	}
	while(read_count > 0);

	close(fd);

	// erase the extra elements
	output.erase(i, -1); 	// till the end

	return output;
}

inline void exec(const Cmd& c)
{
	exec_or_die(c.args);
}

inline DeadProc run(const PendingCmd& c)
{
	return const_cast<PendingCmd&>(c)();
}

inline Proc detach(const PendingCmd& ccmd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(!c.execed_ && "Executed command twice");

	c.execed_ = true;
	return createProcess(c.cmd.args, c.in, c.out, c.err);
}

inline Proc detachRedirIn(const PendingCmd& ccmd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.in==0 && "Capturing redirected output");

	c.in = PIPE;

	return detach(c);
}

inline Proc detachRedirOut(const PendingCmd& ccmd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.out==1 && "Capturing redirected output");

	c.out = PIPE;

	return detach(c);
}

inline Proc detachRedirInOut(const PendingCmd& ccmd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.in==0 && "Rediredcting redirected input");

	c.in = PIPE;

	return detachRedirOut(c);
}

inline PendingCmd operator,(const PendingCmd& left, const Cmd& right)
{
	run(left);
	return PendingCmd(right);
}

inline PendingCmd operator,(DeadProc, const Cmd& right)
{
	return PendingCmd(right);
}

inline PendingCmd operator|(const PendingCmd& left, const Cmd& right)
{
	fd_t leftOut = detachRedirOut(left).out;
	return PendingCmd(right, leftOut);
}


inline DeadProc operator&&(const PendingCmd& cleft, const Cmd& cright)
{
	auto& left = const_cast<PendingCmd&>(cleft);
	auto& right = const_cast<Cmd&>(cright);
	DeadProc leftProc = left();

	if(leftProc)
		return right();

	return leftProc;
}

inline DeadProc operator&&(DeadProc p, const Cmd& ccmd)
{
	auto& cmd = const_cast<Cmd&>(ccmd);
	if(p)
		return cmd();

	return p;
}

inline DeadProc operator||(const PendingCmd& cleft, const Cmd& cright)
{
	auto& left = const_cast<PendingCmd&>(cleft);
	auto& right = const_cast<Cmd&>(cright);
	DeadProc leftProc = left();

	if(!leftProc)
		return right();

	return leftProc;
}

inline DeadProc operator||(DeadProc p, const Cmd& ccmd)
{
	auto& cmd = const_cast<Cmd&>(ccmd);
	if(!p)
		return cmd();

	return p;
}

inline PendingCmd& operator>(const PendingCmd& c, std::string file)
{
	fd_t fd = _cppipe::open_or_throw(std::move(file), O_WRONLY | O_CREAT | O_TRUNC);
	return c > fd;
}
inline PendingCmd& operator>(const PendingCmd& ccmd, fd_t fd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.out == 1 && "ERROR: Output is already redirected!");

	c.out = fd;
	return c;
}

inline PendingCmd& operator>>(const PendingCmd& c, std::string file)
{
	fd_t fd = _cppipe::open_or_throw(std::move(file), O_WRONLY | O_CREAT | O_APPEND);
	return c > fd;
}
inline PendingCmd& operator>>(const PendingCmd& c, fd_t fd)
{
	return c > fd;
}

inline PendingCmd& operator>=(const PendingCmd& c, std::string file)
{
	fd_t fd = _cppipe::open_or_throw(std::move(file), O_WRONLY | O_CREAT | O_TRUNC);
	return c >= fd;
}
inline PendingCmd& operator>=(const PendingCmd& ccmd, fd_t fd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.err == 2 && "ERROR: Error output is already redirected!");

	c.err = fd;
	return c;
}

inline PendingCmd& operator>>=(const PendingCmd& c, std::string file)
{
	fd_t fd = _cppipe::open_or_throw(std::move(file), O_WRONLY | O_CREAT | O_APPEND);
	return c >= fd;
}
inline PendingCmd& operator>>=(const PendingCmd& c, fd_t fd)
{
	return c >= fd;
}

inline PendingCmd& operator<(const PendingCmd& c, std::string file)
{
	fd_t fd = _cppipe::open_or_throw(std::move(file), O_RDONLY);
	return c < fd;
}
inline PendingCmd& operator<(const PendingCmd& ccmd, fd_t fd)
{
	auto& c = const_cast<PendingCmd&>(ccmd);
	assert(c.in == 0 && "ERROR: Input is already redirected!");

	c.in = fd;
	return c;
}

inline PendingCmd operator&(const PendingCmd& left, const Cmd& right)
{
	detach(left);
	return PendingCmd(right);
}

inline std::ostream& operator<<(std::ostream& s, const Cmd& c)
{
	for(const std::string& arg: c.args)
		s << '"' << arg << '"' << ' ';
	return s;
}
