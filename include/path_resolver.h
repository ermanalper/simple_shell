#pragma once

#include <stddef.h>

/*
 * Resolves a command name to the full path of an executable file.
 *
 * - If cmd contains a '/', it is checked directly (no PATH search).
 * - Otherwise every directory in PATH is searched in order; an empty
 *   PATH entry means the current directory.
 *
 * On success the full path is written to out and 0 is returned.
 * On failure -1 is returned and errno is set:
 *   ENOENT       - no such command was found
 *   EACCES       - a file was found but it is not executable / not a regular file
 *   ENAMETOOLONG - the resulting path does not fit into out
 */
int resolve_command_path(const char* cmd, char* out, size_t out_size);

/* Re-reads the PATH environment variable (call it if PATH is changed). */
void reload_path(void);

/* Frees the cached copy of PATH. */
void free_path_cache(void);
