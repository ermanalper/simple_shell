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
#define MAX_LINE 80 /* 80 chars per line, per command, should be enough. */
 
/* The setup function below will not return any value, but it will just: read
in the next command line; separate it into distinct arguments (using blanks as
delimiters), and set the args array entries to point to the beginning of what
will become null-terminated, C-style strings. */

int setup(char inputBuffer[], char *args[],int *background)
{
    int length, /* # of characters in the command line */
        i,      /* loop index for accessing inputBuffer array */
        start,  /* index where beginning of next command parameter is */
        ct;     /* index of where to place the next parameter into args[] */
    int in_quotes = 0; /* flag to track whether we are inside double quotes */

    ct = 0;

    /* read what the user enters on the command line */
    length = read(STDIN_FILENO,inputBuffer,MAX_LINE);

    /* 0 is the system predefined file descriptor for stdin (standard input),
       which is the user's screen in this case. inputBuffer by itself is the
       same as &inputBuffer[0], i.e. the starting address of where to store
       the command that is read, and length holds the number of characters
       read in. inputBuffer is not a null terminated C-string. */

    start = -1;
    if (length == 0)
        exit(0);            /* ^d was entered, end of user command stream */

/* the signal interrupted the read system call */
/* if the process is in the read() system call, read returns -1
  However, if this occurs, errno is set to EINTR. We can check this  value
  and disregard the -1 value */
    if ( (length < 0) && (errno != EINTR) ) {
        perror("error reading the command");
	exit(-1);           /* terminate with error code of -1 */
    }

//	printf(">>%s<<",inputBuffer);
    for (i=0;i<length;i++){ /* examine every character in the inputBuffer */

        switch (inputBuffer[i]){
	    case '"':                 /* toggle quote state and strip quote delimiters */
		if (!in_quotes){
		    in_quotes = 1;
		    if (start == -1)
			start = i + 1; /* start token after opening quote */
		} else {
		    in_quotes = 0;
		    inputBuffer[i] = '\0'; /* terminate token at closing quote */
		    if (start != -1){
			args[ct] = &inputBuffer[start];
			ct++;
			start = -1;
		    }
		}
		break;

	    case ' ':
	    case '\t' :               /* argument separators */
		if (in_quotes)        /* ignore whitespace inside quotes */
		    break;
		if(start != -1){
                    args[ct] = &inputBuffer[start];    /* set up pointer */
		    ct++;
		}
                inputBuffer[i] = '\0'; /* add a null char; make a C string */
		start = -1;
		break;

            case '\n':                 /* should be the final char examined */
		if (start != -1){
                    args[ct] = &inputBuffer[start];
		    ct++;
		}
                inputBuffer[i] = '\0';
                args[ct] = NULL; /* no more arguments to this command */
		break;

	    default :             /* some other character */
		if (!in_quotes && inputBuffer[i] == '&'){ /* only treat '&' as background outside quotes */
		    *background = 1;
		    /* close the token before '&' (e.g. "ls&"), but do not add '&' itself to args */
		    if (start != -1){
			args[ct] = &inputBuffer[start];
			ct++;
		    }
		    inputBuffer[i] = '\0';
		    start = -1;
		    break;
		}
		if (start == -1)
		    start = i;
	} /* end of switch */
     }    /* end of for */
     args[ct] = NULL; /* just in case the input line was > 80 */

	//for (i = 0; i <= ct; i++)
	//	printf("args %d = %s\n",i,args[i]);

	return ct;
} /* end of setup routine */


static int expand_alias(char *alias_buf, size_t buf_size, char *args[], int argc, int max_args)
{
	const char *alias_cmd = get_command_by_name(args[0]);
	if (alias_cmd == NULL) {
		return argc; // not an alias
	}

	// copy the previously aliased cmd
	strncpy(alias_buf, alias_cmd, buf_size - 1);
	alias_buf[buf_size - 1] = '\0';

	char *extra_args[MAX_LINE / 2 + 1];
	int extra_count = 0;
	for (int i = 1; i < argc; i++) {
		extra_args[extra_count++] = args[i];
	}

	// tokenize the alias cmd and put before the args
	int new_argc = 0;
	char *token = strtok(alias_buf, " \t");
	while (token != NULL && new_argc < max_args - 1) {
		args[new_argc++] = token;
		token = strtok(NULL, " \t");
	}

	// add the additional args
	for (int i = 0; i < extra_count && new_argc < max_args - 1; i++) {
		args[new_argc++] = extra_args[i];
	}

	args[new_argc] = NULL;
	return new_argc;
}
int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	char inputBuffer[MAX_LINE];   /* buffer to hold command entered */
	char aliasBuffer[MAX_LINE];   /* for alias expansion */
	char commandBuffer[PATH_MAX]; /* full path of the command found in PATH */
	int background;               /* equals 1 if a command is followed by '&' */
	char *args[MAX_LINE/2 + 1];   /* command line arguments */
	int argc;

	/* reap finished background processes so that they do not become zombies */
	if (install_sigchld_handler() == -1)
		exit(EXIT_FAILURE);

	while (1){
		background = 0;
		printf("myshell: ");
		/* setup() calls exit() when Control-D is entered */
		argc = setup(inputBuffer, args, &background);
		if (argc == 0 || args[0] == NULL) { continue; }

		// see if it is an alias
		argc = expand_alias(aliasBuffer, sizeof(aliasBuffer), args, argc, MAX_LINE/2 + 1);

		builtin_fn_t builtin = find_builtin_fn(args[0]);
		if (builtin != NULL)
		{
			// built-in function: runs inside the shell, no new process
			printf("builtin\n");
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
			/* child: the signal mask survives execv, so unblock SIGCHLD again
			   for the new program. Handlers are reset to default by execv. */
			restore_sigmask(&prev_mask);
			execv(commandBuffer, args);
			/* execv returns only on error */
			perror(args[0]);
			_exit(127);
		}

		/* parent */
		if (background)
		{
			/* do not wait: remember the process, the SIGCHLD handler reaps it */
			add_bg_process(pid);
			printf("[%d]\n", (int)pid);
		}
		else
		{
			/* foreground: wait until it terminates, then prompt again */
			wait_for_foreground(pid);
		}
		restore_sigmask(&prev_mask);
	}
}
