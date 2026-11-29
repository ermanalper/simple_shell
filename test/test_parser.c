#include "../include/parser.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static char buffer[MAX_LINE + 1];
static char* args[MAX_ARGS];
static int background;

// tokenize needs a string it can modify
static int parse(const char* line)
{
    strcpy(buffer, line);
    background = 0;
    return tokenize(buffer, args, MAX_ARGS, &background);
}

static void test_simple(void)
{
    assert(parse("  ls \t -l  ") == 2);
    assert(strcmp(args[0], "ls") == 0 && strcmp(args[1], "-l") == 0);
    assert(args[2] == NULL && background == 0);
    assert(parse("") == 0 && args[0] == NULL);
    assert(parse(" \t ") == 0);
}

static void test_quotes(void)
{
    assert(parse("alias \"ls -l\" list") == 3);
    assert(strcmp(args[1], "ls -l") == 0 && strcmp(args[2], "list") == 0);
    assert(parse("echo a\"b c\"d") == 2 && strcmp(args[1], "ab cd") == 0);
    assert(parse("echo \"\" x") == 3 && strcmp(args[1], "") == 0);
    assert(parse("echo \"abc") == -1);
}

static void test_background(void)
{
    assert(parse("sleep 5 &") == 2 && background == 1);
    assert(parse("sleep 5&") == 2 && background == 1 && strcmp(args[1], "5") == 0);
    assert(parse("sleep 5 &  ") == 2 && background == 1);
    assert(parse("echo \"a & b\"") == 2 && background == 0);
    assert(parse("sleep 5 & ls") == -1);
    assert(parse("sleep 5 & &") == -1);
    assert(parse("&") == -1);
}

static void test_operators(void)
{
    assert(parse("a < b > c >> d 2> e") == 9);
    assert(args[1] == OP_IN && args[3] == OP_OUT && args[5] == OP_APPEND && args[7] == OP_ERR);
    // a quoted operator is a normal argument
    assert(parse("echo \">\"") == 2);
    assert(args[1] != OP_OUT && strcmp(args[1], ">") == 0);
}

static void test_limits(void)
{
    char line[MAX_LINE + 1];
    for (int i = 0; i < MAX_LINE; i++) {
        line[i] = (i % 2 == 0) ? 'a' : ' ';
    }
    line[MAX_LINE] = '\0';
    assert(parse(line) == 64); // the longest possible line fits
    strcpy(buffer, line);
    assert(tokenize(buffer, args, 10, &background) == -1);
}

int main(void)
{
    test_simple();
    test_quotes();
    test_background();
    test_operators();
    test_limits();
    printf("[PASS] All parser tests passed.\n");
    return 0;
}
