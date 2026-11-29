#include "../include/process_control.h"
#include "../include/bg_process_list.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

// 1 if stdin is a terminal, so there is a terminal to give to the children
static int has_terminal = 0;

// terminal settings of the shell. A program killed by ^Z (e.g. vim) cannot clean
// up after itself, so the shell restores them.
static struct termios shell_modes;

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

/*
 * ^Z sends SIGTSTP. Its default action would stop the shell itself, so it has
 * to be caught. If there is a foreground process, its group (the process and
 * its descendants) is killed. Otherwise the signal has no effect.
 * Only async-signal-safe functions are used here (kill is one of them).
 */
static void sigtstp_handler(int sig)
{
    (void)sig;
    int saved_errno = errno;

    if (foreground_pid > 0) {
        kill(-(pid_t)foreground_pid, SIGKILL); // negative: the whole group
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

int init_process_control(void)
{
    if (install_sigchld_handler() == -1) {
        return -1;
    }

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = sigtstp_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART; // ^Z must not interrupt read() at the prompt
    if (sigaction(SIGTSTP, &sa, NULL) == -1) {
        perror("sigaction(SIGTSTP)");
        return -1;
    }

    // While a child owns the terminal, the shell is a background group. Taking
    // the terminal back from there sends SIGTTOU, which would stop the shell.
    if (signal(SIGTTOU, SIG_IGN) == SIG_ERR) {
        perror("signal(SIGTTOU)");
        return -1;
    }

    if (isatty(STDIN_FILENO)) {
        if (tcgetattr(STDIN_FILENO, &shell_modes) == -1) {
            perror("tcgetattr");
            return -1;
        }
        has_terminal = 1;
    }
    return 0;
}

void setup_child_process(int background)
{
    // The child becomes the leader of a new group whose id is its own pid.
    // Everything it forks stays in this group, so one kill() reaches all of them.
    setpgid(0, 0);

    // Done by the child itself, before execv: when the new program starts it
    // already owns the terminal, so it can read the keyboard.
    if (!background) {
        give_terminal_to(getpid());
    }

    // SIGTTOU is ignored in the shell, and an ignored signal stays ignored after execv
    signal(SIGTTOU, SIG_DFL);
    signal(SIGTSTP, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
}

void give_terminal_to(pid_t pgid)
{
    if (has_terminal) {
        // it may fail if the process has already finished, this is not a problem
        tcsetpgrp(STDIN_FILENO, pgid);
    }
}

int wait_for_foreground(pid_t pid)
{
    int status = 0;
    int result = 0;
    foreground_pid = pid; // from now on the SIGTSTP handler may kill it

    while (1) {
        // WUNTRACED: also return when the child is stopped, not only when it ends
        if (waitpid(pid, &status, WUNTRACED) == -1) {
            if (errno == EINTR) {
                continue; // interrupted by another signal, wait again
            }
            perror("waitpid");
            result = -1;
            break;
        }

        if (WIFSTOPPED(status)) {
            if (WSTOPSIG(status) == SIGTSTP) {
                // ^Z: the terminal has stopped the group, this shell has to terminate it
                kill(-pid, SIGKILL);
            }
            continue; // not finished yet, wait for its real end
        }
        break; // exited or killed by a signal
    }

    foreground_pid = 0;

    if (has_terminal) {
        give_terminal_to(getpgrp()); // the shell reads the keyboard again
        if (result == 0 && WIFSIGNALED(status)) {
            // killed in the middle (^Z, ^C): fix the terminal, start a new line
            tcsetattr(STDIN_FILENO, TCSADRAIN, &shell_modes);
            printf("\n");
        }
    }
    return result == -1 ? -1 : status;
}

pid_t get_foreground_pid(void)
{
    return (pid_t)foreground_pid;
}
