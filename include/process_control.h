#pragma once

#include <signal.h>
#include <sys/types.h>

/*
 * Prepares the shell: installs the signal handlers and, if stdin is a
 * terminal, remembers it so that it can be given to the foreground process.
 * Returns 0 on success, -1 on error.
 */
int init_process_control(void);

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
 * Called in the child, before execv: puts the child into its own process
 * group, gives it the terminal if it runs in the foreground, and sets the
 * signals changed by the shell back to their defaults.
 */
void setup_child_process(int background);

/*
 * Makes the process group pgid the foreground group of the terminal. From then
 * on it can read the keyboard, and ^Z / ^C are sent to it and not to the shell.
 * Does nothing if the shell is not connected to a terminal.
 */
void give_terminal_to(pid_t pgid);

/*
 * Waits until the foreground child pid terminates, then takes the terminal
 * back. If the child is stopped by ^Z, its whole process group is killed.
 * SIGCHLD must be blocked by the caller, otherwise the handler may reap
 * the child first. Returns the wait status, or -1 on error.
 */
int wait_for_foreground(pid_t pid);

/* pid of the current foreground process, or 0 if there is none. */
pid_t get_foreground_pid(void);
