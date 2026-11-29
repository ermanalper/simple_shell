#include "../include/path_resolver.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// cached copy of the PATH environment variable, read once on first use
static char* path_cache = NULL;

void free_path_cache(void)
{
    free(path_cache);
    path_cache = NULL;
}

void reload_path(void)
{
    free_path_cache();

    const char* env = getenv("PATH");
    if (env == NULL) {
        // no PATH: fall back to a sane default like most shells do
        env = "/usr/local/bin:/usr/bin:/bin";
    }

    size_t len = strlen(env) + 1;
    path_cache = (char*) malloc(len);
    if (path_cache) {
        memcpy(path_cache, env, len);
    } else {
        fprintf(stderr, "Could not allocate space for PATH\n");
    }
}

/*
 * Returns 0 if path is a regular file the user may execute.
 * Otherwise returns -1 and sets errno (ENOENT or EACCES).
 */
static int check_executable(const char* path)
{
    struct stat st;
    if (stat(path, &st) == -1) {
        errno = ENOENT;
        return -1;
    }
    if (!S_ISREG(st.st_mode)) {     // directories etc. cannot be executed
        errno = EACCES;
        return -1;
    }
    if (access(path, X_OK) == -1) { // no execute permission for this user
        errno = EACCES;
        return -1;
    }
    return 0;
}

// IMPORTANT: This does not check subdirectories. Only level 1 directories (given path is level 0)
int resolve_command_path(const char* cmd, char* out, size_t out_size)
{
    if (cmd == NULL || cmd[0] == '\0' || out == NULL || out_size == 0) {
        errno = ENOENT;
        return -1;
    }

    // a path was given (e.g. ./prog or /bin/ls): do not search PATH
    if (strchr(cmd, '/') != NULL) {
        if (strlen(cmd) >= out_size) {
            errno = ENAMETOOLONG;
            return -1;
        }
        if (check_executable(cmd) == -1) {
            return -1;
        }
        strcpy(out, cmd);
        return 0;
    }

    if (path_cache == NULL) {
        reload_path();
        if (path_cache == NULL) {
            errno = ENOENT;
            return -1;
        }
    }

    int found_without_permission = 0;
    int path_too_long = 0;
    const char* dir = path_cache;

    while (1) {
        // the current directory entry ends at the next ':' or at the end of the string
        const char* colon = strchr(dir, ':');
        size_t dir_len = colon ? (size_t)(colon - dir) : strlen(dir);

        int written;
        if (dir_len == 0) {
            // empty entry ("::", leading or trailing ':') means current directory
            written = snprintf(out, out_size, "./%s", cmd);
        } else {
            written = snprintf(out, out_size, "%.*s/%s", (int)dir_len, dir, cmd);
        }

        if (written > 0 && (size_t)written < out_size) {
            if (check_executable(out) == 0) {
                return 0;
            }
            if (errno == EACCES) {
                // remember it, but keep searching: a later directory may have an executable one
                found_without_permission = 1;
            }
        } else {
            path_too_long = 1;
        }

        if (colon == NULL) {
            break;
        }
        dir = colon + 1;
    }

    out[0] = '\0';
    if (found_without_permission) {
        errno = EACCES;
    } else if (path_too_long) {
        errno = ENAMETOOLONG;
    } else {
        errno = ENOENT;
    }
    return -1;
}
