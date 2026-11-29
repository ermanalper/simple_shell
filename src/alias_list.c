#include "../include/alias_list.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Aliases are kept in a singly linked list. head is used to walk the list, tail
 * makes adding to the end fast. A removed alias is not freed, only marked with
 * is_deleted (soft delete), so its node can be used again for the same name.
 */
static AliasNode* head = NULL;
static AliasNode* tail = NULL;

// returns a copy of src allocated with malloc, or NULL if there is no memory
static char* dup_str(const char* src)
{
    size_t len = strlen(src) + 1;
    char* copy = (char*) malloc(len);
    if (copy) {
        memcpy(copy, src, len);
    }
    return copy;
}

/*
 * Finds the node with the given name, returns NULL if there is none.
 * Removed aliases are also searched if include_deleted is 1.
 */
static AliasNode* get_alias_by_name(const char* name, int include_deleted)
{
    for (AliasNode* cur = head; cur != NULL; cur = cur->next) {
        if ((include_deleted || !cur->is_deleted) && strcmp(cur->name, name) == 0) {
            return cur;
        }
    }
    return NULL;
}

/*
 * Adds an alias. If the name is already in the list (removed or not), its
 * command is replaced. The strings are copied, because the arguments point into
 * the input buffer, which changes with the next command.
 * Returns 0 on success, -1 on error.
 */
int add_alias(const char* name, const char* command)
{
    if (!name || !command) return -1;

    // override the previously deleted alias
    AliasNode* existing = get_alias_by_name(name, 1);
    if (existing) {
        char* new_cmd = dup_str(command);
        if (!new_cmd) {
            fprintf(stderr, "Could not allocate space for alias command\n");
            return -1;
        }
        free(existing->command);
        existing->command = new_cmd;
        existing->is_deleted = 0;
        return 0;
    }

    // the name is new: create a node
    AliasNode* new_alias = (AliasNode*) malloc(sizeof(AliasNode));
    if (!new_alias) {
        fprintf(stderr, "Could not allocate space for new alias\n");
        return -1;
    }

    new_alias->name = dup_str(name);
    new_alias->command = dup_str(command);
    if (!new_alias->name || !new_alias->command) {
        fprintf(stderr, "Could not allocate space for alias strings\n");
        // free(NULL) does nothing, so it does not matter which one failed
        free(new_alias->name);
        free(new_alias->command);
        free(new_alias);
        return -1;
    }

    new_alias->is_deleted = 0;
    new_alias->next = NULL;

    // add the node to the end of the list
    if (head == NULL) {
        head = tail = new_alias;
    } else {
        tail->next = new_alias;
        tail = new_alias;
    }
    return 0;
}

// returns the command of an alias, or NULL if there is no such alias
const char* get_command_by_name(const char* name)
{
    AliasNode* alias = get_alias_by_name(name, 0);
    return alias ? alias->command : NULL;
}

// marks the alias as removed, returns -1 if there is no such alias
int remove_alias_by_name(const char* name)
{
    AliasNode* alias = get_alias_by_name(name, 0);
    if (!alias) {
        fprintf(stderr, "unalias: could not find alias '%s'\n", name);
        return -1;
    }
    alias->is_deleted = 1;
    return 0;
}

// prints the aliases that are not removed (alias -l)
void print_aliases(void)
{
    for (AliasNode* cur = head; cur != NULL; cur = cur->next) {
        if (!cur->is_deleted) {
            printf("\t%s \"%s\"\n", cur->name, cur->command);
        }
    }
}

// frees the whole list, called before the shell exits
void free_alias_list(void)
{
    AliasNode* current = head;
    while (current != NULL) {
        AliasNode* to_be_deleted = current;
        // move on before the node is freed
        current = current->next;
        free(to_be_deleted->name);
        free(to_be_deleted->command);
        free(to_be_deleted);
    }
    head = NULL;
    tail = NULL;
}