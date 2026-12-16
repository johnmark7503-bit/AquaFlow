#include "db.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    remove("tests/test.db");
    assert(db_open("tests/test.db"));
    assert(db_init());
    Household h = {
        .id = "H-100",
        .owner = "Test Owner",
        .address = "Test Address",
        .contact = "",
        .initial_reading = 100.0,
        .registration_date = "2026-01-01",
        .status = "Active"
    };
    assert(db_household_add(&h));
    assert(db_reading_add("H-100", 1, 2026, 160.0, "2026-01-31"));
    assert(!db_reading_add("H-100", 1, 2026, 170.0, "2026-01-31"));
    assert(db_alert_refresh(50.0));
    Alert alerts[10];
    assert(db_alert_list(alerts, 10) == 1);
    assert(db_alert_review(alerts[0].id));
    assert(db_bill_generate("H-100", 1, 2026));
    Bill bills[10];
    assert(db_bill_list(bills, 10, "") == 1);
    assert(db_payment_record(bills[0].id, 100.0, "Cash"));
    assert(db_bill_list(bills, 10, "") == 1);
    assert(strcmp(bills[0].status, "Partially Paid") == 0);
    assert(db_export_csv("tests/report.csv", 1, 2026));
    FILE *report = fopen("tests/report.csv", "rb");
    assert(report != NULL);
    fclose(report);
    assert(db_backup("tests/backup.db"));
    db_close();
    assert(db_open("tests/test.db"));
    Household loaded;
    assert(db_household_get("H-100", &loaded));
    assert(strcmp(loaded.owner, "Test Owner") == 0);
    db_close();
    remove("tests/test.db");
    remove("tests/report.csv");
    remove("tests/backup.db");
    puts("database tests passed");
    return 0;
}
