#include "../include/parser.h"

#include <stdio.h>
#include <string.h>

char OP_IN[]     = "<";
char OP_OUT[]    = ">";
char OP_APPEND[] = ">>";
char OP_ERR[]    = "2>";

// returns the matching operator, or the token itself if it is a normal argument
static char* to_operator(char* token)
{
    char* operators[] = {OP_IN, OP_OUT, OP_APPEND, OP_ERR};
    for (int i = 0; i < 4; i++) {
        if (strcmp(token, operators[i]) == 0) {
            return operators[i];
        }
    }
    return token;
}

int tokenize(char *line, char *args[], int max_args, int *background)
{
    int argc = 0;
    int in_quotes = 0;   // are we between two double quotes?
    int was_quoted = 0;  // did the current token contain a quote?
    int seen_amp = 0;    // was an unquoted '&' seen?
    char* start = NULL;  // beginning of the current token, NULL if there is none
    int w = 0;           // write index: characters are moved left over the quotes

    for (int r = 0; ; r++) {
        char c = line[r];

        if (c == '\0' && in_quotes) {
            fprintf(stderr, "myshell: syntax error: missing closing quote\n");
            return -1;
        }

        // end of a token (w <= r, so writing the '\0' never destroys unread characters)
        if (!in_quotes && (c == ' ' || c == '\t' || c == '\n' || c == '&' || c == '\0')) {
            if (start != NULL) {
                line[w++] = '\0';
                if (argc >= max_args - 1) { // keep one place for NULL
                    fprintf(stderr, "myshell: too many arguments\n");
                    return -1;
                }
                // a quoted ">" is only text
                args[argc++] = was_quoted ? start : to_operator(start);
                start = NULL;
            }
            if (c == '\0') {
                break;
            }
            if (c == '&') {
                if (seen_amp || argc == 0) {
                    fprintf(stderr, "myshell: syntax error near '&'\n");
                    return -1;
                }
                seen_amp = 1;
            }
            continue;
        }

        if (seen_amp) {
            fprintf(stderr, "myshell: syntax error: '&' must be at the end of the line\n");
            return -1;
        }

        if (start == NULL) { // first character of a new token
            start = &line[w];
            was_quoted = 0;
        }

        if (c == '"') {      // quotes are not copied to the argument
            in_quotes = !in_quotes;
            was_quoted = 1;
        } else {
            line[w++] = c;
        }
    }

    args[argc] = NULL;
    if (seen_amp) {
        *background = 1;
    }
    return argc;
}
