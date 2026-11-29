#include "../include/parser.h"
#include "../include/redirection.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static char buffer[MAX_LINE + 1];
static char* args[MAX_ARGS];
static Redirection r;

static int parse(const char* line)
{
    int background = 0;
    strcpy(buffer, line);
    int argc = tokenize(buffer, args, MAX_ARGS, &background);
    assert(argc >= 0);
    return parse_redirections(args, argc, &r);
}

static void test_none(void)
{
    assert(parse("ls -l") == 2 && !has_redirection(&r));
}

static void test_each_operator(void)
{
    assert(parse("ls -l > f") == 2 && strcmp(r.out_file, "f") == 0 && r.append == 0);
    assert(strcmp(args[1], "-l") == 0 && args[2] == NULL);
    assert(parse("ls >> f") == 1 && strcmp(r.out_file, "f") == 0 && r.append == 1);
    assert(parse("sort < f") == 1 && strcmp(r.in_file, "f") == 0);
    assert(parse("ls 2> f") == 1 && strcmp(r.err_file, "f") == 0 && r.out_file == NULL);
}

static void test_combined(void)
{
    // operators can be anywhere, the arguments after them are kept
    assert(parse("sort < in -r > out 2> err") == 2);
    assert(strcmp(args[0], "sort") == 0 && strcmp(args[1], "-r") == 0 && args[2] == NULL);
    assert(strcmp(r.in_file, "in") == 0);
    assert(strcmp(r.out_file, "out") == 0);
    assert(strcmp(r.err_file, "err") == 0);
}

static void test_errors(void)
{
    assert(parse("ls >") == -1);
    assert(parse("ls > > f") == -1);
    assert(parse("> f") == -1);
    assert(parse("ls > a > b") == -1);
}

int main(void)
{
    test_none();
    test_each_operator();
    test_combined();
    test_errors();
    printf("[PASS] All redirection tests passed.\n");
    return 0;
}
