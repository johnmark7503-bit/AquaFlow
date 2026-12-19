#ifndef AQUAFLOW_DB_H
#define AQUAFLOW_DB_H

#include <sqlite3.h>
#include <stdbool.h>

typedef struct {
    char id[32];
    char owner[96];
    char address[192];
    char contact[40];
    double initial_reading;
    char registration_date[20];
    char status[24];
} Household;

typedef struct {
    int id;
    char name[96];
    char email[128];
    char password_hash[65];
    char password_salt[37];
    char auth_provider[16];
    char google_id[128];
    char avatar_url[256];
    char created_at[20];
} User;

typedef struct {
    int id;
    char household_id[32];
    char owner[96];
    int month;
    int year;
    double previous_reading;
    double current_reading;
    double consumption;
    char reading_date[20];
} MeterReading;

typedef struct {
    int id;
    char bill_number[40];
    char household_id[32];
    char owner[96];
    int month;
    int year;
    double consumption;
    double amount;
    double paid;
    char status[24];
    char created_at[20];
} Bill;

typedef struct {
    int household_count;
    int reading_count;
    int bill_count;
    int unpaid_bills;
    int alert_count;
    double month_consumption;
    double month_revenue;
    double average_consumption;
} DashboardStats;

typedef struct {
    int id;
    char household_id[32];
    char owner[96];
    int month;
    int year;
    double consumption;
    double threshold;
    char status[16];
    char created_at[20];
} Alert;

typedef struct {
    int id;
    char household_id[32];
    char owner[96];
    int month;
    int year;
    double consumption;
    double amount;
    double paid;
    char status[24];
} ReportRow;

typedef struct {
    int month;
    double consumption;
    double amount;
} MonthlyValue;

bool db_open(const char *path);
void db_close(void);
const char *db_error(void);
bool db_init(void);
bool db_backup(const char *destination);

bool db_household_add(const Household *household);
bool db_household_update(const Household *household);
bool db_household_delete(const char *id);
bool db_household_get(const char *id, Household *out);
int db_household_list(Household *rows, int capacity, const char *search);

bool db_user_create(const char *name, const char *email,
                    const char *password);
bool db_user_auth(const char *username, const char *password, User *out);
bool db_user_update_name(int id, const char *name);
bool db_user_update_profile(int id, const char *name, const char *email);
bool db_user_change_password(int id, const char *current_password,
                             const char *new_password);
bool db_user_delete(int id);
bool db_google_user_get_or_create(const char *google_id,
                                  const char *email, const char *name,
                                  const char *avatar_url, User *out);

bool db_reading_add(const char *household_id, int month, int year,
                    double current_reading, const char *date);
bool db_reading_update(int id, double current_reading, const char *date);
bool db_reading_delete(int id);
int db_reading_list(MeterReading *rows, int capacity, const char *search);
bool db_reading_previous(const char *household_id, int month, int year,
                         double *previous);
bool db_reading_exists(const char *household_id, int month, int year);

bool db_bill_generate(const char *household_id, int month, int year);
bool db_payment_record(int bill_id, double amount, const char *method);
bool db_bill_delete(int bill_id);
int db_bill_list(Bill *rows, int capacity, const char *search);

bool db_dashboard_stats(DashboardStats *stats, int month, int year);
int db_alert_list(Alert *rows, int capacity);
bool db_alert_review(int id);
bool db_alert_refresh(double threshold);

bool db_setting_get(const char *key, char *value, int capacity);
bool db_setting_set(const char *key, const char *value);
int db_monthly_values(MonthlyValue *rows, int capacity, int year);
int db_report_rows(ReportRow *rows, int capacity, int month, int year,
                   const char *search);
bool db_export_csv(const char *path, int month, int year);

#endif
