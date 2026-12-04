// spawn_wait <program> [args...]
//
// Runs a program as a child process, waits for it and returns its exit status.
//
// It exists for IDE schemes (see "firmware from the host project" in
// cmake/ExosHost.cmake): Xcode launches a scheme's executable under its
// debugger, which stops at every exec and cannot debug system binaries, so a
// script interpreter is a poor scheme executable. This is a plain executable
// built by the project itself; the tool it starts runs outside the debugger.
//
// Built for the host with the system's headers (not an ExOS application).

#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static pid_t _child = 0;

static void _forward(int sig)
{
	if (_child > 0)
		kill(_child, sig);
}

int main(int argc, char *argv[])
{
	if (argc < 2)
	{
		fprintf(stderr, "usage: %s <program> [args...]\n", argv[0]);
		return 2;
	}

	// NOTE: a kill of this process (the IDE's stop button) cannot be forwarded;
	// the child is expected to notice that its parent is gone
	signal(SIGINT, _forward);
	signal(SIGTERM, _forward);
	signal(SIGHUP, _forward);

	int error = posix_spawnp(&_child, argv[1], NULL, NULL, &argv[1], environ);
	if (error != 0)
	{
		fprintf(stderr, "%s: cannot run %s: %s\n", argv[0], argv[1], strerror(error));
		return 127;
	}

	int status = 0;
	while (waitpid(_child, &status, 0) < 0)
	{
		// interrupted by a forwarded signal: keep waiting
	}
	return WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}
