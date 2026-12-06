/*
 * test_AEAP_ALAP_improve.c
 *
 * Minimal coverage test for the AEAP_ALAP_improve stub.
 * This function is declared in RTGS.h and implemented in
 * source/RTGS-AEAP_ALAP_improve.c but is not currently wired into any
 * scheduling mode, so it is exercised directly here.
 */

#include "RTGS.h"
#include <stdio.h>

int main(void)
{
    int ret = AEAP_ALAP_improve(NULL, 0, 0, 16, NULL, NULL);
    if (ret != 16) {
        printf("FAIL: AEAP_ALAP_improve returned %d, expected 16\n", ret);
        return 1;
    }
    printf("PASS: AEAP_ALAP_improve returned %d as expected\n", ret);
    return 0;
}
