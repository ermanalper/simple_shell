#include "../include/process_control.h"
#include "../include/bg_process_list.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>

// pid of the process the shell is currently waiting for (0 = none)
static volatile sig_atomic_t foreground_pid = 0;

/*
 * Reaps every child that has terminated. Only background children can be
 * reaped here: the shell blocks SIGCHLD while it waits for a foreground child.
 *
 * remove_bg_process_by_pid() only walks the list and sets a flag (no malloc,
 * no printing). The main program blocks SIGCHLD whenever it adds to or frees
 * the list, so the handler never sees the list in a half-modified state.
 */
static void sigchld_handler(int sig)
{
    (void)sig;
    int saved_errno = errno; // waitpid may change errno of the interrupted code

    pid_t pid;
    int status;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        remove_bg_process_by_pid((int)pid);
    }

    errno = saved_errno;
}

int install_sigchld_handler(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigchld_handler;
    sigemptyset(&sa.sa_mask);
    // SA_RESTART: read() in setup() is restarted instead of failing with EINTR
    // SA_NOCLDSTOP: no signal when a child is only stopped, not terminated
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;

    if (sigaction(SIGCHLD, &sa, NULL) == -1) {
        perror("sigaction(SIGCHLD)");
        return -1;
    }
    return 0;
}

void block_sigchld(sigset_t* prev)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGCHLD);
    sigprocmask(SIG_BLOCK, &mask, prev);
}

void restore_sigmask(const sigset_t* prev)
{
    sigprocmask(SIG_SETMASK, prev, NULL);
}

int wait_for_foreground(pid_t pid)
{
    int status;
    foreground_pid = pid;

    // waitpid can be interrupted by other signals (e.g. ^Z later), so retry on EINTR
    while (waitpid(pid, &status, 0) == -1) {
        if (errno != EINTR) {
            perror("waitpid");
            foreground_pid = 0;
            return -1;
        }
    }

    foreground_pid = 0;
    return status;
}

pid_t get_foreground_pid(void)
{
    return (pid_t)foreground_pid;
}
