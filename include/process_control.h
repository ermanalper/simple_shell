#pragma once

#include <signal.h>
#include <sys/types.h>

/*
 * Installs the SIGCHLD handler that reaps finished background
 * processes, so that they do not stay as zombies.
 */
int install_sigchld_handler(void);

/*
 * Blocks SIGCHLD and stores the previous signal mask in prev.
 * While SIGCHLD is blocked the handler cannot run, so it is safe to
 * modify the background process list or to wait for a specific child.
 */
void block_sigchld(sigset_t* prev);

/* Restores the signal mask saved by block_sigchld(). */
void restore_sigmask(const sigset_t* prev);

/*
 * Waits until the foreground child pid terminates.
 * SIGCHLD must be blocked by the caller, otherwise the handler may reap
 * the child first. Returns the wait status, or -1 on error.
 */
int wait_for_foreground(pid_t pid);

/* pid of the current foreground process, or 0 if there is none. */
pid_t get_foreground_pid(void);
