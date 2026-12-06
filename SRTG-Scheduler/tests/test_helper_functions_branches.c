/*
 * test_helper_functions_branches.c
 *
 * Exercises scheduler helper function branches not reached by the
 * integration tests, including list insertion edge cases.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

static int count_generic_nodes(genericBackupNode *head)
{
    int c = 0;
    while (head != NULL) { c++; head = head->next; }
    return c;
}

static genericBackupNode *make_gb_node(int data)
{
    genericBackupNode *n = (genericBackupNode *)malloc(sizeof(genericBackupNode));
    n->data = data;
    n->next = NULL;
    return n;
}

static int test_position_insert_preScheduledJobs(void)
{
    genericBackupNode *head = NULL;
    genericBackupNode *n;

    // NULL head
    head = position_insert_preScheduledJobs(head, make_gb_node(1), 1);
    if (count_generic_nodes(head) != 1 || head->data != 1) {
        printf("FAIL: position_insert_preScheduledJobs NULL head\n");
        return 1;
    }

    // Insert at position 1
    head = position_insert_preScheduledJobs(head, make_gb_node(2), 1);
    if (count_generic_nodes(head) != 2 || head->data != 2) {
        printf("FAIL: position_insert_preScheduledJobs position 1\n");
        return 1;
    }

    // Insert at position 3 (append via insert_preScheduledJobs)
    head = position_insert_preScheduledJobs(head, make_gb_node(3), 3);
    if (count_generic_nodes(head) != 3) {
        printf("FAIL: position_insert_preScheduledJobs append count\n");
        return 1;
    }

    // Insert at invalid position (position 5 when length is 3)
    head = position_insert_preScheduledJobs(head, make_gb_node(4), 5);
    if (count_generic_nodes(head) != 3) {
        printf("FAIL: position_insert_preScheduledJobs invalid position\n");
        return 1;
    }

    printf("PASS: position_insert_preScheduledJobs branches\n");
    return 0;
}

static int test_insert_preScheduledJobs(void)
{
    genericBackupNode *head = NULL;
    head = insert_preScheduledJobs(head, make_gb_node(10));
    if (head == NULL || head->data != 10) {
        printf("FAIL: insert_preScheduledJobs NULL head\n");
        return 1;
    }
    head = insert_preScheduledJobs(head, make_gb_node(20));
    if (count_generic_nodes(head) != 2 || head->next->data != 20) {
        printf("FAIL: insert_preScheduledJobs append\n");
        return 1;
    }
    printf("PASS: insert_preScheduledJobs branches\n");
    return 0;
}

static int test_ascending_insert_preScheduledJobs(void)
{
    genericBackupNode *head = NULL;
    head = ascending_insert_preScheduledJobs(head, 5, 15, 4, 1);
    if (count_generic_nodes(head) != 1) {
        printf("FAIL: ascending_insert_preScheduledJobs first insert\n");
        return 1;
    }
    head = ascending_insert_preScheduledJobs(head, 10, 20, 8, 2);
    if (count_generic_nodes(head) != 2) {
        printf("FAIL: ascending_insert_preScheduledJobs second insert\n");
        return 1;
    }
    printf("PASS: ascending_insert_preScheduledJobs branches\n");
    return 0;
}

static int test_print_processorsAllocated_list_empty(void)
{
    GLOBAL_RTGS_DEBUG_MSG = 1;
    print_processorsAllocated_list(NULL);
    printf("PASS: print_processorsAllocated_list empty\n");
    return 0;
}

int main(void)
{
    int failures = 0;
    failures += test_position_insert_preScheduledJobs();
    failures += test_insert_preScheduledJobs();
    failures += test_ascending_insert_preScheduledJobs();
    failures += test_print_processorsAllocated_list_empty();
    return failures ? 1 : 0;
}
