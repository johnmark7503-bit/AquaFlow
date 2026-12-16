#include "core.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static void test_consumption(void) {
    assert(core_calculate_consumption(100.0, 120.0) == 20.0);
    assert(core_calculate_consumption(100.0, 90.0) < 0.0);
    assert(core_calculate_consumption(100.0, 100.0) == 0.0);
}

static void test_progressive_bill(void) {
    double bill = core_calculate_bill(60.0, 1.50, 2.50, 4.00, 20.0, 50.0);
    assert(fabs(bill - 145.0) < 0.001);
    assert(core_calculate_bill(0.0, 1.50, 2.50, 4.00, 20.0, 50.0) == 0.0);
    assert(core_calculate_bill(20.0, 1.50, 2.50, 4.00, 20.0, 50.0) == 30.0);
}

static void test_validation(void) {
    assert(core_valid_household_id("H-1001"));
    assert(!core_valid_household_id("bad id"));
    assert(core_valid_period(12, 2026));
    assert(!core_valid_period(13, 2026));
    assert(core_valid_reading(0.0));
    assert(!core_valid_reading(-1.0));
}

int main(void) {
    test_consumption();
    test_progressive_bill();
    test_validation();
    puts("core tests passed");
    return 0;
}
