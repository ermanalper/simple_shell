CC     = gcc
CFLAGS = -Wall -Wextra -g

# every source file except main, so that the tests can use them too
MODULES = src/alias_list.c src/bg_process_list.c src/builtin.c src/parser.c src/path_resolver.c src/process_control.c src/redirection.c
HEADERS = $(wildcard include/*.h)
TESTS   = test_alias_list test_bg_process_list test_builtin test_parser test_redirection

myshell: src/mainSetup.c $(MODULES) $(HEADERS)
	$(CC) $(CFLAGS) -o $@ src/mainSetup.c $(MODULES)

build/%: test/%.c $(MODULES) $(HEADERS)
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ $< $(MODULES)

# unit tests, then the whole shell is tested on a pseudo terminal
test: myshell $(addprefix build/,$(TESTS))
	@for t in $(TESTS); do ./build/$$t || exit 1; done
	python3 test/test_shell.py

clean:
	rm -rf build myshell

.PHONY: test clean
