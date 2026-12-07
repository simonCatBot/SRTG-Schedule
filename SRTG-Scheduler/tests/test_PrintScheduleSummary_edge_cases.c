/*
 * test_PrintScheduleSummary_edge_cases.c
 *
 * Exercises RTGS_PrintScheduleSummary with jobs that have uncommon
 * schedule_hardware / rtgs_method / rtgs_level combinations, hitting
 * branches in RTGS-helper_functions.c that are not reached by normal
 * scheduler runs.
 */

#include "RTGS.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    jobAttributes jobs[3];
    memset(jobs, 0, sizeof(jobs));

    // Job 0: normal GPU, base method, high level
    jobs[0].processor_req = 4;
    jobs[0].execution_time = 10;
    jobs[0].deadline = 50;
    jobs[0].latest_schedulable_time = 40;
    jobs[0].release_time = 0;
    jobs[0].scheduled_execution = 0;
    jobs[0].completion_time = 10;
    jobs[0].rescheduled_execution = -1;
    jobs[0].schedule_hardware = 1; // GPU
    jobs[0].rtgs_method = 0;         // base
    jobs[0].rtgs_level = 0;          // high
    jobs[0].deadline_flexibility = 0;
    jobs[0].schedule_overhead = 0.01f;

    // Job 1: hardware = 0 (MISSING branch), method/level irrelevant
    jobs[1] = jobs[0];
    jobs[1].schedule_hardware = 0;

    // Job 2: GPU but rtgs_level = 3 (NULL level branch)
    jobs[2] = jobs[0];
    jobs[2].rtgs_level = 3;

    // Set globals required by RTGS_PrintScheduleSummary
    GLOBAL_RTGS_METHOD = 0;
    GLOBAL_GPU_JOBS = 2;
    GLOBAL_CPU_JOBS = 1;
    GLOBAL_MAX_PROCESSORS = 16;
    GLOBAL_RTGS_DEBUG_MSG = 3; // enable CSV/HTML output

    int ret = RTGS_PrintScheduleSummary(1, 3, jobs);
    if (ret != RTGS_SUCCESS) {
        printf("FAIL: RTGS_PrintScheduleSummary returned %d\n", ret);
        return 1;
    }

    // Create a file named RTGS-Summary to force mkdir/fopen failures
    system("rm -rf RTGS-Summary");
    FILE *f = fopen("RTGS-Summary", "w");
    if (f) fclose(f);
    ret = RTGS_PrintScheduleSummary(1, 3, jobs);
    remove("RTGS-Summary");
    system("rm -rf RTGS-Summary");
    if (ret == RTGS_SUCCESS) {
        printf("FAIL: RTGS_PrintScheduleSummary should have failed when RTGS-Summary is a file\n");
        return 1;
    }

    printf("PASS: RTGS_PrintScheduleSummary handled edge cases and file errors\n");
    return 0;
}
