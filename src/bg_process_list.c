#include "../include/bg_process_list.h"

#include <stdio.h>
#include <stdlib.h>

/*
 * Background processes are kept in a singly linked list. When a process ends or
 * moves to the foreground, its node is not freed, only is_still_bg becomes 0
 * (soft delete). The SIGCHLD handler removes processes from this list, and it
 * is not allowed to call free().
 */
static BgProcessNode* head = NULL;
static BgProcessNode* tail = NULL;

/*
 * Finds the node with the given pid, returns NULL if there is none.
 * Removed processes are also searched if include_inactive is 1.
 */
static BgProcessNode* get_node_by_pid(int pid, int include_inactive)
{
    for (BgProcessNode* cur = head; cur != NULL; cur = cur->next) {
        if ((include_inactive || cur->is_still_bg) && cur->pid == pid) {
            return cur;
        }
    }
    return NULL;
}

/*
 * Adds a process to the list. SIGCHLD must be blocked by the caller.
 * Returns 0 on success, -1 on error.
 */
int add_bg_process(int pid)
{
    if (pid <= 0) {
        return -1;
    }

    // add previously removed (soft delete) process
    BgProcessNode* existing = get_node_by_pid(pid, 1);
    if (existing) {
        existing->is_still_bg = 1;
        return 0;
    }

    // the pid is new: create a node
    BgProcessNode* new_node = (BgProcessNode*) malloc(sizeof(BgProcessNode));
    if (!new_node) {
        fprintf(stderr, "Could not allocate space for new background process\n");
        return -1;
    }

    new_node->pid = pid;
    new_node->is_still_bg = 1;
    new_node->next = NULL;

    // add the node to the end of the list
    if (head == NULL) {
        head = tail = new_node;
    } else {
        tail->next = new_node;
        tail = new_node;
    }
    return 0;
}

// returns the node of a running background process, or NULL (used by fg)
BgProcessNode* find_bg_process_by_pid(int pid)
{
    return get_node_by_pid(pid, 0);
}

/*
 * Marks the process as no longer in the background, returns -1 if it is not
 * found. Also called in the SIGCHLD handler, so there is no malloc, free or print.
 */
int remove_bg_process_by_pid(int pid)
{
    BgProcessNode* node = get_node_by_pid(pid, 0);
    if (!node) {
        return -1;
    }
    node->is_still_bg = 0;
    return 0;
}

// returns 1 if at least one background process is running (used by exit)
int has_active_bg_process(void)
{
    for (BgProcessNode* cur = head; cur != NULL; cur = cur->next) {
        if (cur->is_still_bg) {
            return 1;
        }
    }
    return 0;
}

// frees the whole list, called before the shell exits
void free_bg_process_list(void)
{
    BgProcessNode* current = head;
    while (current != NULL) {
        BgProcessNode* to_be_deleted = current;
        // move on before the node is freed
        current = current->next;
        free(to_be_deleted);
    }
    head = NULL;
    tail = NULL;
}