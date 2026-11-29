#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <limits.h>
#include "../include/alias_list.h"
#include "../include/builtin.h"
#include "../include/path_resolver.h"
#include "../include/bg_process_list.h"
#include "../include/process_control.h"
#include "../include/parser.h"
#include "../include/redirection.h"

/* The setup function below reads in the next command line and separates it into
distinct arguments (using blanks as delimiters). The args array entries are set
to point to the beginning of what will become null-terminated, C-style strings.

It returns the number of arguments. 0 means that there is nothing to execute:
an empty line, or a line with an error (the message is already printed). */

int setup(char inputBuffer[], char *args[],int *background)
{
    int length = 0,    /* # of characters stored in inputBuffer */
        too_long = 0,  /* flag: the line has more than MAX_LINE characters */
        ct;            /* # of arguments */
    char c;

    /* Read what the user enters, one character at a time until the end of the
       line. One big read() could also take the following lines when stdin is a
       file, and then they would be mixed with this command. */
    while (1){
        ssize_t n = read(STDIN_FILENO, &c, 1);

        if (n < 0){
            /* a signal interrupted the read system call: just read again */
            if (errno == EINTR)
                continue;
            perror("error reading the command");
            exit(-1);          /* terminate with error code of -1 */
        }
        if (n == 0){
            if (length == 0 && !too_long)
                exit(0);       /* ^d was entered, end of user command stream */
            break;             /* last line of a file without a newline */
        }
        if (c == '\n')
            break;
        if (length < MAX_LINE)
            inputBuffer[length++] = c;
        else
            too_long = 1;      /* read the rest of the line, but do not store it */
    }
    inputBuffer[length] = '\0';

    if (too_long){
        fprintf(stderr, "myshell: a line cannot be longer than %d characters\n", MAX_LINE);
        return 0;
    }

    ct = tokenize(inputBuffer, args, MAX_ARGS, background);
    return ct < 0 ? 0 : ct;
} /* end of setup routine */


/*
 * If the first argument is an alias, replaces it with the arguments of the
 * aliased command. The other arguments are kept after them:
 *     alias "ls -l" list   ->   "list /tmp" becomes "ls -l /tmp"
 *
 * alias_buf holds the copy of the command that args points to.
 * Returns the new number of arguments, or -1 on error.
 */
static int expand_alias(char *alias_buf, size_t buf_size, char *args[], int argc, int max_args, int *background)
{
	const char *alias_cmd = get_command_by_name(args[0]);
	if (alias_cmd == NULL) {
		return argc; // not an alias
	}

	// tokenize modifies the string, so work on a copy of the aliased command
	strncpy(alias_buf, alias_cmd, buf_size - 1);
	alias_buf[buf_size - 1] = '\0';

	// the same parser is used, so operators and '&' work inside an alias too
	char *alias_args[MAX_ARGS];
	int alias_argc = tokenize(alias_buf, alias_args, MAX_ARGS, background);
	if (alias_argc < 0) {
		return -1;
	}

	int extra_count = argc - 1; // arguments after the alias name
	int new_argc = alias_argc + extra_count;
	if (new_argc > max_args - 1) {
		fprintf(stderr, "myshell: too many arguments\n");
		return -1;
	}

	// move the extra arguments (+ NULL) to their new place, then put the command before them
	memmove(&args[alias_argc], &args[1], (extra_count + 1) * sizeof(args[0]));
	memcpy(args, alias_args, alias_argc * sizeof(args[0]));
	return new_argc;
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	char inputBuffer[MAX_LINE + 1]; /* buffer to hold command entered */
	char aliasBuffer[MAX_LINE + 1]; /* for alias expansion */
	char commandBuffer[PATH_MAX]; /* full path of the command found in PATH */
	int background;               /* equals 1 if a command is followed by '&' */
	char *args[MAX_ARGS];         /* command line arguments */
	Redirection redirection;      /* files given with < > >> 2> */
	int argc;

	/* install the signal handlers (SIGCHLD for background processes, SIGTSTP for ^Z) */
	if (init_process_control() == -1)
		exit(EXIT_FAILURE);

	while (1){
		background = 0;
		printf("myshell: ");
		/* setup() calls exit() when Control-D is entered */
		argc = setup(inputBuffer, args, &background);
		if (argc == 0 || args[0] == NULL) { continue; }

		// see if it is an alias
		argc = expand_alias(aliasBuffer, sizeof(aliasBuffer), args, argc, MAX_ARGS, &background);
		if (argc <= 0) { continue; }

		// take the redirections out of the arguments
		argc = parse_redirections(args, argc, &redirection);
		if (argc <= 0) { continue; }

		builtin_fn_t builtin = find_builtin_fn(args[0]);
		if (builtin != NULL)
		{
			// built-in function: runs inside the shell, no new process
			if (has_redirection(&redirection))
			{
				// the shell would have to redirect its own streams
				fprintf(stderr, "%s: redirection is not supported for built-in commands\n", args[0]);
				continue;
			}
			builtin(argc, args);
			continue;
		}

		// not a built-in function: search the command in PATH
		if (resolve_command_path(args[0], commandBuffer, sizeof(commandBuffer)) == -1)
		{
			perror(args[0]);
			continue;
		}

		/* Block SIGCHLD before fork. Otherwise a very short child could finish
		   and be reaped by the handler before the parent adds it to the
		   background list, or before the parent starts waiting for it. */
		sigset_t prev_mask;
		block_sigchld(&prev_mask);

		pid_t pid = fork();
		if (pid < 0)
		{
			perror("Cannot fork");
			restore_sigmask(&prev_mask);
			continue;
		}

		if (pid == 0)
		{
			/* child: own process group, terminal and default signals */
			setup_child_process(background);

			/* the signal mask survives execv, so unblock SIGCHLD again for
			   the new program */
			restore_sigmask(&prev_mask);

			/* the redirected streams stay open in the new program */
			if (apply_redirections(&redirection) == -1)
				_exit(EXIT_FAILURE);

			execv(commandBuffer, args);
			/* execv returns only on error */
			perror(args[0]);
			_exit(127);
		}

		/* parent: also sets the group, because the child may not have run yet.
		   If the child was faster this call may fail, that is not a problem. */
		setpgid(pid, pid);

		if (background)
		{
			/* do not wait: remember the process, the SIGCHLD handler reaps it */
			add_bg_process(pid);
			printf("[%d]\n", (int)pid);
		}
		else
		{
			/* foreground: wait until it terminates, then prompt again
			   (the child takes the terminal itself, see setup_child_process) */
			wait_for_foreground(pid);
		}
		restore_sigmask(&prev_mask);
	}
}
