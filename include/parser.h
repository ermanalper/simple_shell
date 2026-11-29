#pragma once

/* limit given in the project description: 128 characters per line */
#define MAX_LINE 128
/* A line of 128 characters has at most 64 tokens. An alias can add another
   line in front of it, so 128 tokens + the NULL terminator is always enough. */
#define MAX_ARGS (MAX_LINE + 1)

/*
 * Redirection operators. When the parser sees an operator that is not quoted,
 * it stores one of these pointers in args[]. They are compared by ADDRESS
 * (args[i] == OP_OUT), not with strcmp. This is how  echo ">"  (a normal
 * argument) is told apart from  echo >  (an operator).
 */
extern char OP_IN[];     /* <  */
extern char OP_OUT[];    /* >  */
extern char OP_APPEND[]; /* >> */
extern char OP_ERR[];    /* 2> */

/*
 * Splits line into arguments. The line is modified: quotes are removed, every
 * argument is null-terminated and args[] points into the line.
 * *background is set to 1 if the line ends with '&' (otherwise not changed).
 *
 * Returns the number of arguments, or -1 if there is a syntax error
 * (the error message is already printed to stderr).
 */
int tokenize(char *line, char *args[], int max_args, int *background);
