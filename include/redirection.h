#pragma once

/* Files given with < > >> 2> on the command line (NULL = not redirected). */
typedef struct Redirection {
    const char* in_file;  // <
    const char* out_file; // > or >>
    const char* err_file; // 2>
    int append;           // 1 if out_file was given with >>
} Redirection;

/*
 * Finds the redirection operators in args, stores the file names in r and
 * removes both from args, because the program must not see them:
 *     {"sort", "<", "in", "-r"}  ->  {"sort", "-r"} and r->in_file = "in"
 *
 * Returns the new number of arguments, or -1 on a syntax error.
 */
int parse_redirections(char *args[], int argc, Redirection *r);

/* Returns 1 if at least one stream is redirected. */
int has_redirection(const Redirection *r);

/*
 * Opens the files and connects them to stdin, stdout and stderr with dup2().
 * Must be called in the CHILD, between fork() and execv(): the shell keeps its
 * own streams, and the new program inherits the redirected ones.
 *
 * Returns 0 on success, -1 on error (the message is already printed).
 */
int apply_redirections(const Redirection *r);
