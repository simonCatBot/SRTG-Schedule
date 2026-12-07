/*
 * test_ALAP_ALT_helpers.c
 *
 * Direct unit tests for the Phase 1 ALAP_advanced rollback helpers
 * and RTGS_Cleanup.
 */

#include "RTGS.h"
#include <stdio.h>
#include <stdlib.h>

extern genericBackupNode *GLOBAL_preScheduleList;

int main(void)
{
    int failures = 0;

    // preScheduleList_count
    {
        genericBackupNode nodes[3];
        for (int i = 0; i < 2; i++) {
            nodes[i].next = &nodes[i + 1];
            nodes[i].processors_allocated = i + 1;
        }
        nodes[2].next = NULL;
        nodes[2].processors_allocated = 3;

        int c = preScheduleList_count(nodes);
        if (c != 3) {
            printf("FAIL: preScheduleList_count expected 3, got %d\n", c);
            failures++;
        } else {
            printf("PASS: preScheduleList_count\n");
        }
    }

    // preScheduleList_backup and restore
    {
        genericBackupNode nodes[3];
        int backup[3];
        for (int i = 0; i < 3; i++) {
            nodes[i].processors_allocated = (i + 1) * 10;
            nodes[i].next = (i < 2) ? &nodes[i + 1] : NULL;
        }
        preScheduleList_backup(nodes, backup, 3);
        nodes[0].processors_allocated = 1;
        nodes[1].processors_allocated = 2;
        nodes[2].processors_allocated = 3;
        preScheduleList_restore(nodes, backup, 3);
        if (nodes[0].processors_allocated != 10 || nodes[1].processors_allocated != 20 || nodes[2].processors_allocated != 30) {
            printf("FAIL: preScheduleList_restore did not restore values\n");
            failures++;
        } else {
            printf("PASS: preScheduleList_backup/restore\n");
        }
    }

    // alap_advanced_reject_job
    {
        jobAttributes jobs[1];
        jobs[0].schedule_hardware = 0;
        int old_cpu = GLOBAL_CPU_JOBS;
        int ret = alap_advanced_reject_job(0, jobs, 42);
        if (ret != 42 || jobs[0].schedule_hardware != 2 || GLOBAL_CPU_JOBS != old_cpu + 1) {
            printf("FAIL: alap_advanced_reject_job did not reject job correctly\n");
            failures++;
        } else {
            printf("PASS: alap_advanced_reject_job\n");
        }
    }

    // RTGS_Cleanup
    {
        GLOBAL_preScheduleList = (genericBackupNode *)malloc(sizeof(genericBackupNode));
        GLOBAL_preScheduleList->next = (genericBackupNode *)malloc(sizeof(genericBackupNode));
        GLOBAL_preScheduleList->next->next = NULL;
        RTGS_Cleanup();
        if (GLOBAL_preScheduleList != NULL) {
            printf("FAIL: RTGS_Cleanup did not free GLOBAL_preScheduleList\n");
            failures++;
        } else {
            printf("PASS: RTGS_Cleanup\n");
        }
    }

    return failures ? 1 : 0;
}
