#include "../include/redirection.h"
#include "../include/parser.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

// rw-r--r--
#define CREATE_MODE (S_IRUSR | S_IWUSR | S_IRGRP | S_IROTH)

static int is_operator(const char* arg)
{
    // compared by address, see parser.h
    return arg == OP_IN || arg == OP_OUT || arg == OP_APPEND || arg == OP_ERR;
}

int parse_redirections(char *args[], int argc, Redirection *r)
{
    r->in_file = NULL;
    r->out_file = NULL;
    r->err_file = NULL;
    r->append = 0;

    int kept = 0; // number of real arguments, they are moved to the front of args
    for (int i = 0; i < argc; i++) {
        if (!is_operator(args[i])) {
            args[kept++] = args[i];
            continue;
        }

        char* op = args[i];
        // the next argument must be the file name
        if (i + 1 >= argc || is_operator(args[i + 1])) {
            fprintf(stderr, "myshell: syntax error: file name expected after '%s'\n", op);
            return -1;
        }
        const char* file = args[++i];

        // choose the field that belongs to the operator
        const char** target;
        if (op == OP_IN) {
            target = &r->in_file;
        } else if (op == OP_ERR) {
            target = &r->err_file;
        } else {
            target = &r->out_file;
            r->append = (op == OP_APPEND);
        }

        if (*target != NULL) {
            fprintf(stderr, "myshell: syntax error: the same stream is redirected twice\n");
            return -1;
        }
        *target = file;
    }

    args[kept] = NULL;
    if (kept == 0) {
        fprintf(stderr, "myshell: syntax error: command expected\n");
        return -1;
    }
    return kept;
}

int has_redirection(const Redirection *r)
{
    return r->in_file != NULL || r->out_file != NULL || r->err_file != NULL;
}

// opens file and makes target_fd (0, 1 or 2) refer to it
static int redirect(const char* file, int flags, int target_fd)
{
    int fd = open(file, flags, CREATE_MODE);
    if (fd == -1) {
        perror(file);
        return -1;
    }
    if (fd == target_fd) { // possible only if target_fd was closed before
        return 0;
    }
    if (dup2(fd, target_fd) == -1) {
        perror("dup2");
        close(fd);
        return -1;
    }
    // target_fd refers to the file now, the first descriptor is not needed
    if (close(fd) == -1) {
        perror("close");
        return -1;
    }
    return 0;
}

int apply_redirections(const Redirection *r)
{
    if (r->in_file != NULL && redirect(r->in_file, O_RDONLY, STDIN_FILENO) == -1) {
        return -1;
    }

    if (r->out_file != NULL) {
        // >> writes to the end of the file, > deletes the old content first
        int flags = O_WRONLY | O_CREAT | (r->append ? O_APPEND : O_TRUNC);
        if (redirect(r->out_file, flags, STDOUT_FILENO) == -1) {
            return -1;
        }
    }

    // stderr is the last one, so the errors above are still seen on the screen
    if (r->err_file != NULL
        && redirect(r->err_file, O_WRONLY | O_CREAT | O_TRUNC, STDERR_FILENO) == -1) {
        return -1;
    }
    return 0;
}
