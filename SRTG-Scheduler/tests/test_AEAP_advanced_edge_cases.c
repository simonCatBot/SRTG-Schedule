/*
 * test_AEAP_advanced_edge_cases.c
 *
 * Direct unit test for AEAP_advanced to hit the entry-guard branch
 * (GLOBAL_preScheduleList == NULL) and the debug-print branch.
 */

#include "RTGS.h"
#include <stdio.h>

/* AEAP_advanced is not declared in RTGS.h, so declare it here. */
extern int AEAP_advanced(
    jobAttributes *jobAttributesList,
    int jobNumber,
    int present_time,
    int processors_available,
    scheduledResourceNode **processorsAllocatedList,
    scheduledResourceNode **jobScheduledQueueList);

int main(void)
{
    jobAttributes jobs[1];
    scheduledResourceNode *procList = NULL;
    scheduledResourceNode *queueList = NULL;

    jobs[0].execution_time = 10;
    jobs[0].processor_req = 4;

    GLOBAL_preScheduleList = NULL;
    GLOBAL_RTGS_DEBUG_MSG = 3;

    int ret = AEAP_advanced(jobs, 0, 0, 16, &procList, &queueList);
    if (ret != RTGS_ERROR_NOT_SUPPORTED) {
        printf("FAIL: AEAP_advanced with NULL preScheduleList returned %d, expected %d\n",
               ret, RTGS_ERROR_NOT_SUPPORTED);
        return 1;
    }

    printf("PASS: AEAP_advanced entry guard rejected NULL preScheduleList\n");
    return 0;
}
