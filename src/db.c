#include "db.h"
#include "core.h"
#include <glib.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static sqlite3 *database;
static char error_message[256];

static void set_error(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(error_message, sizeof(error_message), format, args);
    va_end(args);
}

static void set_sqlite_error(void) {
    set_error("%s", database ? sqlite3_errmsg(database) : "Database is closed");
}

static bool exec_sql(const char *sql) {
    char *message = NULL;
    int rc = sqlite3_exec(database, sql, NULL, NULL, &message);
    if (rc != SQLITE_OK) {
        set_error("%s", message ? message : sqlite3_errmsg(database));
        sqlite3_free(message);
        return false;
    }
    return true;
}

static void now_text(char *out, int capacity) {
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    if (tm) strftime(out, (size_t)capacity, "%Y-%m-%d", tm);
    else snprintf(out, (size_t)capacity, "1970-01-01");
}

static bool bind_text(sqlite3_stmt *stmt, int index, const char *text) {
    return sqlite3_bind_text(stmt, index, text, -1, SQLITE_TRANSIENT) == SQLITE_OK;
}

static char *hash_password(const char *salt, const char *password) {
    char *input = g_strconcat(salt, password, NULL);
    char *hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256,
                                               input, -1);
    g_free(input);
    return hash;
}

static bool step_done(sqlite3_stmt *stmt) {
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        set_sqlite_error();
        return false;
    }

    return true;
}

static double setting_double(const char *key, double fallback) {
    char value[64] = "";
    if (!db_setting_get(key, value, sizeof(value))) return fallback;
    double result = fallback;
    core_parse_double(value, &result);
    return result;
}

static bool upgrade_legacy_default_admin(void) {
    sqlite3_stmt *stmt = NULL;
    const char *select =
        "SELECT id,password_salt,password_hash FROM users "
        "WHERE email=? AND name=? AND auth_provider='local' LIMIT 1";
    if (sqlite3_prepare_v2(database, select, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    if (!bind_text(stmt, 1, "admin") ||
        !bind_text(stmt, 2, "Administrator")) {
        set_sqlite_error();
        sqlite3_finalize(stmt);
        return false;
    }
    int rc = sqlite3_step(stmt);
    if (rc == SQLITE_DONE) {
        sqlite3_finalize(stmt);
        return true;
    }
    if (rc != SQLITE_ROW) {
        set_sqlite_error();
        sqlite3_finalize(stmt);
        return false;
    }

    int id = sqlite3_column_int(stmt, 0);
    char *salt = g_strdup((const char *)sqlite3_column_text(stmt, 1));
    char *stored_hash = g_strdup(
        (const char *)sqlite3_column_text(stmt, 2));
    sqlite3_finalize(stmt);
    char *legacy_hash = hash_password(salt, "admin");
    gboolean is_legacy_default =
        g_strcmp0(legacy_hash, stored_hash) == 0;
    g_free(legacy_hash);
    g_free(salt);
    if (!is_legacy_default) {
        g_free(stored_hash);
        return true;
    }

    char *new_salt = g_uuid_string_random();
    char *new_hash = hash_password(new_salt, "admin123");
    const char *update =
        "UPDATE users SET password_salt=?,password_hash=? "
        "WHERE id=? AND password_hash=?";
    if (sqlite3_prepare_v2(database, update, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        g_free(new_salt);
        g_free(new_hash);
        g_free(stored_hash);
        return false;
    }
    bool ok = bind_text(stmt, 1, new_salt) &&
              bind_text(stmt, 2, new_hash) &&
              sqlite3_bind_int(stmt, 3, id) == SQLITE_OK &&
              sqlite3_bind_text(stmt, 4, stored_hash, -1,
                                SQLITE_TRANSIENT) == SQLITE_OK &&
              step_done(stmt);
    int finalize_rc = sqlite3_finalize(stmt);
    if (finalize_rc != SQLITE_OK && ok) {
        set_error("%s", sqlite3_errstr(finalize_rc));
        ok = false;
    }
    g_free(new_salt);
    g_free(new_hash);
    g_free(stored_hash);
    if (ok) g_print("AquaFlow: upgraded the built-in admin account.\n");
    return ok;
}

bool db_open(const char *path) {
    if (database) db_close();
    int rc = sqlite3_open(path, &database);
    if (rc != SQLITE_OK) {
        set_sqlite_error();
        sqlite3_close(database);
        database = NULL;
        return false;
    }
    sqlite3_busy_timeout(database, 5000);
    exec_sql("PRAGMA foreign_keys = ON;");
    return true;
}

void db_close(void) {
    if (database) sqlite3_close(database);
    database = NULL;
}

const char *db_error(void) {
    return error_message;
}

bool db_init(void) {
    static const char schema[] =
        "PRAGMA foreign_keys=ON;"
        "CREATE TABLE IF NOT EXISTS households("
        "id TEXT PRIMARY KEY,owner_name TEXT NOT NULL,address TEXT NOT NULL,"
        "contact TEXT NOT NULL DEFAULT '',initial_reading REAL NOT NULL DEFAULT 0,"
        "registration_date TEXT NOT NULL,status TEXT NOT NULL DEFAULT 'Active');"
        "CREATE TABLE IF NOT EXISTS meter_readings("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,household_id TEXT NOT NULL,"
        "month INTEGER NOT NULL,year INTEGER NOT NULL,"
        "previous_reading REAL NOT NULL,current_reading REAL NOT NULL,"
        "consumption REAL NOT NULL,reading_date TEXT NOT NULL,"
        "UNIQUE(household_id,month,year),"
        "FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS bills("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,bill_number TEXT NOT NULL UNIQUE,"
        "household_id TEXT NOT NULL,month INTEGER NOT NULL,year INTEGER NOT NULL,"
        "consumption REAL NOT NULL,amount REAL NOT NULL,"
        "payment_status TEXT NOT NULL DEFAULT 'Unpaid',created_at TEXT NOT NULL,"
        "UNIQUE(household_id,month,year),"
        "FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS payments("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,bill_id INTEGER NOT NULL,"
        "amount REAL NOT NULL,payment_date TEXT NOT NULL,payment_method TEXT NOT NULL,"
        "FOREIGN KEY(bill_id) REFERENCES bills(id) ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS alerts("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,household_id TEXT NOT NULL,"
        "month INTEGER NOT NULL,year INTEGER NOT NULL,consumption REAL NOT NULL,"
        "threshold REAL NOT NULL,status TEXT NOT NULL DEFAULT 'New',"
        "created_at TEXT NOT NULL,UNIQUE(household_id,month,year),"
        "FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE);"
        "CREATE TABLE IF NOT EXISTS settings("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,setting_key TEXT NOT NULL UNIQUE,"
        "setting_value TEXT NOT NULL);"
        "CREATE TABLE IF NOT EXISTS users("
        "id INTEGER PRIMARY KEY AUTOINCREMENT,name TEXT NOT NULL,"
        "email TEXT NOT NULL UNIQUE,password_hash TEXT NOT NULL,"
        "password_salt TEXT NOT NULL,auth_provider TEXT NOT NULL DEFAULT 'local',"
        "google_id TEXT,avatar_url TEXT,created_at TEXT NOT NULL);"
        "INSERT OR IGNORE INTO settings(setting_key,setting_value) VALUES"
        "('tier1_rate','1.50'),('tier2_rate','2.50'),('tier3_rate','4.00'),"
        "('tier1_limit','20'),('tier2_limit','50'),"
        "('alert_threshold','50'),('app_name','AquaFlow');";
    if (!database) {
        set_error("Database is not open");
        return false;
    }
    if (!exec_sql(schema)) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, "SELECT COUNT(*) FROM users",
                           -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    int rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        set_sqlite_error();
        sqlite3_finalize(stmt);
        return false;
    }
    int user_count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    if (user_count == 0) {
        if (!db_user_create("Administrator", "admin", "admin123"))
            return false;
        g_print("AquaFlow: default admin account created (username: admin).\n");
    } else if (!upgrade_legacy_default_admin()) {
        return false;
    }
    return true;
}

bool db_user_create(const char *name, const char *email,
                    const char *password) {
    if (!database || !name || !email || !password) return false;
    sqlite3_stmt *check = NULL;
    const char *check_sql =
        "SELECT 1 FROM users WHERE email=? LIMIT 1";
    if (sqlite3_prepare_v2(database, check_sql, -1, &check, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool exists = bind_text(check, 1, email) &&
                  sqlite3_step(check) == SQLITE_ROW;
    sqlite3_finalize(check);
    if (exists) return false;
    char *salt = g_uuid_string_random();
    char *hash = hash_password(salt, password);
    char created_at[20];
    now_text(created_at, sizeof(created_at));
    const char *sql =
        "INSERT OR IGNORE INTO users"
        "(name,email,password_hash,password_salt,auth_provider,"
        "created_at) VALUES(?,?,?,?,?,?)";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        g_free(salt);
        g_free(hash);
        return false;
    }
    bool ok = bind_text(stmt, 1, name) &&
              bind_text(stmt, 2, email) &&
              bind_text(stmt, 3, hash) &&
              bind_text(stmt, 4, salt) &&
              bind_text(stmt, 5, "local") &&
              bind_text(stmt, 6, created_at) &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    g_free(salt);
    g_free(hash);
    return ok;
}

bool db_user_auth(const char *username, const char *password, User *out) {
    error_message[0] = '\0';
    if (!database) {
        set_error("Database connection is not open");
        return false;
    }
    if (!username || !password || !out) {
        set_error("Invalid sign-in request");
        return false;
    }
    const char *sql =
        "SELECT id,name,email,password_hash,password_salt,auth_provider,"
        "COALESCE(google_id,''),COALESCE(avatar_url,''),created_at "
        "FROM users WHERE email=? OR name=? LIMIT 1";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    if (!bind_text(stmt, 1, username) ||
        !bind_text(stmt, 2, username)) {
        set_sqlite_error();
        sqlite3_finalize(stmt);
        return false;
    }
    int rc = sqlite3_step(stmt);
    bool ok = false;
    if (rc == SQLITE_ROW) {
        const char *salt = (const char *)sqlite3_column_text(stmt, 4);
        const char *stored_hash =
            (const char *)sqlite3_column_text(stmt, 3);
        char *candidate = hash_password(salt, password);
        if (g_strcmp0(candidate, stored_hash) == 0) {
            memset(out, 0, sizeof(*out));
            out->id = sqlite3_column_int(stmt, 0);
            snprintf(out->name, sizeof(out->name), "%s",
                     sqlite3_column_text(stmt, 1));
            snprintf(out->email, sizeof(out->email), "%s",
                     sqlite3_column_text(stmt, 2));
            snprintf(out->password_hash, sizeof(out->password_hash), "%s",
                     stored_hash);
            snprintf(out->password_salt, sizeof(out->password_salt), "%s",
                     salt);
            snprintf(out->auth_provider, sizeof(out->auth_provider), "%s",
                     sqlite3_column_text(stmt, 5));
            snprintf(out->google_id, sizeof(out->google_id), "%s",
                     sqlite3_column_text(stmt, 6));
            snprintf(out->avatar_url, sizeof(out->avatar_url), "%s",
                     sqlite3_column_text(stmt, 7));
            snprintf(out->created_at, sizeof(out->created_at), "%s",
                     sqlite3_column_text(stmt, 8));
            ok = true;
        } else {
            set_error("Wrong password");
        }
        g_free(candidate);
    } else if (rc == SQLITE_DONE) {
        set_error("User not found");
    } else {
        set_sqlite_error();
    }
    int finalize_rc = sqlite3_finalize(stmt);
    if (finalize_rc != SQLITE_OK) {
        set_error("%s", sqlite3_errstr(finalize_rc));
        return false;
    }
    return ok;
}

bool db_user_update_name(int id, const char *name) {
    if (!database || id <= 0 || !name || !*name) return false;
    const char *sql = "UPDATE users SET name=? WHERE id=?";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool ok = bind_text(stmt, 1, name) &&
              sqlite3_bind_int(stmt, 2, id) == SQLITE_OK &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_user_update_profile(int id, const char *name, const char *email) {
    if (!database || id <= 0 || !name || !*name || !email || !*email) {
        set_error("Invalid account details");
        return false;
    }
    const char *sql =
        "UPDATE users SET name=?,email=? WHERE id=? "
        "AND NOT EXISTS (SELECT 1 FROM users WHERE email=? AND id<>?)";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool ok = bind_text(stmt, 1, name) &&
              bind_text(stmt, 2, email) &&
              sqlite3_bind_int(stmt, 3, id) == SQLITE_OK &&
              bind_text(stmt, 4, email) &&
              sqlite3_bind_int(stmt, 5, id) == SQLITE_OK &&
              step_done(stmt);
    if (ok) {
        sqlite3_reset(stmt);
        sqlite3_finalize(stmt);
        stmt = NULL;
        const char *count_sql =
            "SELECT changes()";
        if (sqlite3_prepare_v2(database, count_sql, -1, &stmt, NULL) == SQLITE_OK &&
            sqlite3_step(stmt) == SQLITE_ROW &&
            sqlite3_column_int(stmt, 0) == 0) {
            set_error("An account with this email already exists");
            ok = false;
        }
        sqlite3_finalize(stmt);
    } else {
        sqlite3_finalize(stmt);
    }
    return ok;
}

bool db_user_change_password(int id, const char *current_password,
                             const char *new_password) {
    if (!database || id <= 0 || !current_password || !new_password)
        return false;
    const char *select =
        "SELECT password_salt,password_hash FROM users WHERE id=?";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, select, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, id) == SQLITE_OK &&
              sqlite3_step(stmt) == SQLITE_ROW;
    if (!ok) {
        sqlite3_finalize(stmt);
        return false;
    }
    const char *salt = (const char *)sqlite3_column_text(stmt, 0);
    const char *stored = (const char *)sqlite3_column_text(stmt, 1);
    char *candidate = hash_password(salt, current_password);
    ok = g_strcmp0(candidate, stored) == 0;
    g_free(candidate);
    sqlite3_finalize(stmt);
    if (!ok) return false;

    char *new_salt = g_uuid_string_random();
    char *new_hash = hash_password(new_salt, new_password);
    const char *update =
        "UPDATE users SET password_salt=?,password_hash=? WHERE id=?";
    if (sqlite3_prepare_v2(database, update, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        g_free(new_salt);
        g_free(new_hash);
        return false;
    }
    ok = bind_text(stmt, 1, new_salt) &&
         bind_text(stmt, 2, new_hash) &&
         sqlite3_bind_int(stmt, 3, id) == SQLITE_OK &&
         step_done(stmt);
    sqlite3_finalize(stmt);
    g_free(new_salt);
    g_free(new_hash);
    return ok;
}

bool db_user_delete(int id) {
    if (!database || id <= 0) return false;
    const char *sql = "DELETE FROM users WHERE id=?";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, id) == SQLITE_OK &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_google_user_get_or_create(const char *google_id,
                                  const char *email, const char *name,
                                  const char *avatar_url, User *out) {
    if (!database || !google_id || !email || !name || !avatar_url || !out)
        return false;
    const char *select =
        "SELECT id,name,email,password_hash,password_salt,auth_provider,"
        "COALESCE(google_id,''),COALESCE(avatar_url,''),created_at "
        "FROM users WHERE google_id=? OR email=? LIMIT 1";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, select, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool found = bind_text(stmt, 1, google_id) &&
                 bind_text(stmt, 2, email) &&
                 sqlite3_step(stmt) == SQLITE_ROW;
    if (found) {
        int id = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
        stmt = NULL;
        const char *update =
            "UPDATE users SET google_id=?,avatar_url=?,auth_provider='google' "
            "WHERE id=?";
        if (sqlite3_prepare_v2(database, update, -1, &stmt, NULL) != SQLITE_OK) {
            set_sqlite_error();
            return false;
        }
        bool ok = bind_text(stmt, 1, google_id) &&
                  bind_text(stmt, 2, avatar_url) &&
                  sqlite3_bind_int(stmt, 3, id) == SQLITE_OK &&
                  step_done(stmt);
        sqlite3_finalize(stmt);
        if (!ok) return false;
    } else {
        sqlite3_finalize(stmt);
        stmt = NULL;
        const char *insert =
            "INSERT INTO users"
            "(name,email,password_hash,password_salt,auth_provider,"
            "google_id,avatar_url,created_at) VALUES(?,?,?,?,?,?,?,?)";
        if (sqlite3_prepare_v2(database, insert, -1, &stmt, NULL) != SQLITE_OK) {
            set_sqlite_error();
            return false;
        }
        char created_at[20];
        now_text(created_at, sizeof(created_at));
        bool ok = bind_text(stmt, 1, name) &&
                  bind_text(stmt, 2, email) &&
                  bind_text(stmt, 3, "") &&
                  bind_text(stmt, 4, "") &&
                  bind_text(stmt, 5, "google") &&
                  bind_text(stmt, 6, google_id) &&
                  bind_text(stmt, 7, avatar_url) &&
                  bind_text(stmt, 8, created_at) &&
                  step_done(stmt);
        sqlite3_finalize(stmt);
        if (!ok) return false;
    }

    const char *reload =
        "SELECT id,name,email,password_hash,password_salt,auth_provider,"
        "COALESCE(google_id,''),COALESCE(avatar_url,''),created_at "
        "FROM users WHERE google_id=? OR email=? LIMIT 1";
    if (sqlite3_prepare_v2(database, reload, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    bool ok = bind_text(stmt, 1, google_id) &&
              bind_text(stmt, 2, email) &&
              sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) {
        memset(out, 0, sizeof(*out));
        out->id = sqlite3_column_int(stmt, 0);
        snprintf(out->name, sizeof(out->name), "%s",
                 sqlite3_column_text(stmt, 1));
        snprintf(out->email, sizeof(out->email), "%s",
                 sqlite3_column_text(stmt, 2));
        snprintf(out->password_hash, sizeof(out->password_hash), "%s",
                 sqlite3_column_text(stmt, 3));
        snprintf(out->password_salt, sizeof(out->password_salt), "%s",
                 sqlite3_column_text(stmt, 4));
        snprintf(out->auth_provider, sizeof(out->auth_provider), "%s",
                 sqlite3_column_text(stmt, 5));
        snprintf(out->google_id, sizeof(out->google_id), "%s",
                 sqlite3_column_text(stmt, 6));
        snprintf(out->avatar_url, sizeof(out->avatar_url), "%s",
                 sqlite3_column_text(stmt, 7));
        snprintf(out->created_at, sizeof(out->created_at), "%s",
                 sqlite3_column_text(stmt, 8));
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool db_backup(const char *destination) {
    if (!database || !destination) return false;
    sqlite3 *target = NULL;
    if (sqlite3_open(destination, &target) != SQLITE_OK) {
        set_sqlite_error();
        return false;
    }
    sqlite3_backup *backup = sqlite3_backup_init(target, "main", database, "main");
    if (!backup) {
        set_error("%s", sqlite3_errmsg(target));
        sqlite3_close(target);
        return false;
    }
    int rc = sqlite3_backup_step(backup, -1);
    sqlite3_backup_finish(backup);
    sqlite3_close(target);
    if (rc != SQLITE_DONE) {
        set_error("Backup failed");
        return false;
    }
    return true;
}

bool db_household_add(const Household *household) {
    if (!database || !household) return false;
    const char *sql =
        "INSERT INTO households(id,owner_name,address,contact,initial_reading,"
        "registration_date,status) VALUES(?,?,?,?,?,?,?)";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, household->id) &&
              bind_text(stmt, 2, household->owner) &&
              bind_text(stmt, 3, household->address) &&
              bind_text(stmt, 4, household->contact) &&
              sqlite3_bind_double(stmt, 5, household->initial_reading) == SQLITE_OK &&
              bind_text(stmt, 6, household->registration_date) &&
              bind_text(stmt, 7, household->status) &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_household_update(const Household *household) {
    if (!database || !household) return false;
    const char *sql =
        "UPDATE households SET owner_name=?,address=?,contact=?,initial_reading=?,"
        "registration_date=?,status=? WHERE id=?";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, household->owner) &&
              bind_text(stmt, 2, household->address) &&
              bind_text(stmt, 3, household->contact) &&
              sqlite3_bind_double(stmt, 4, household->initial_reading) == SQLITE_OK &&
              bind_text(stmt, 5, household->registration_date) &&
              bind_text(stmt, 6, household->status) &&
              bind_text(stmt, 7, household->id) && step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_household_delete(const char *id) {
    if (!database || !id) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "DELETE FROM households WHERE id=?", -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, id) && step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_household_get(const char *id, Household *out) {
    if (!database || !id || !out) return false;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT id,owner_name,address,contact,initial_reading,"
        "registration_date,status FROM households WHERE id=?";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, id);
    if (ok && sqlite3_step(stmt) == SQLITE_ROW) {
        snprintf(out->id, sizeof(out->id), "%s", sqlite3_column_text(stmt, 0));
        snprintf(out->owner, sizeof(out->owner), "%s", sqlite3_column_text(stmt, 1));
        snprintf(out->address, sizeof(out->address), "%s", sqlite3_column_text(stmt, 2));
        snprintf(out->contact, sizeof(out->contact), "%s", sqlite3_column_text(stmt, 3));
        out->initial_reading = sqlite3_column_double(stmt, 4);
        snprintf(out->registration_date, sizeof(out->registration_date), "%s",
                 sqlite3_column_text(stmt, 5));
        snprintf(out->status, sizeof(out->status), "%s", sqlite3_column_text(stmt, 6));
    } else ok = false;
    sqlite3_finalize(stmt);
    return ok;
}

int db_household_list(Household *rows, int capacity, const char *search) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT id,owner_name,address,contact,initial_reading,"
        "registration_date,status FROM households "
        "WHERE (?='' OR id LIKE '%'||?||'%' OR owner_name LIKE '%'||?||'%') "
        "ORDER BY id";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    const char *term = search ? search : "";
    for (int i = 1; i <= 4; ++i) bind_text(stmt, i, term);
    int count = 0;
    while (count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        Household *r = &rows[count++];
        snprintf(r->id, sizeof(r->id), "%s", sqlite3_column_text(stmt, 0));
        snprintf(r->owner, sizeof(r->owner), "%s", sqlite3_column_text(stmt, 1));
        snprintf(r->address, sizeof(r->address), "%s", sqlite3_column_text(stmt, 2));
        snprintf(r->contact, sizeof(r->contact), "%s", sqlite3_column_text(stmt, 3));
        r->initial_reading = sqlite3_column_double(stmt, 4);
        snprintf(r->registration_date, sizeof(r->registration_date), "%s",
                 sqlite3_column_text(stmt, 5));
        snprintf(r->status, sizeof(r->status), "%s", sqlite3_column_text(stmt, 6));
    }
    sqlite3_finalize(stmt);
    return count;
}

bool db_reading_previous(const char *household_id, int month, int year,
                         double *previous) {
    if (!database || !household_id || !previous) return false;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT current_reading FROM meter_readings "
        "WHERE household_id=? AND (year < ? OR (year=? AND month<?)) "
        "ORDER BY year DESC,month DESC LIMIT 1";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, household_id) &&
              sqlite3_bind_int(stmt, 2, year) == SQLITE_OK &&
              sqlite3_bind_int(stmt, 3, year) == SQLITE_OK &&
              sqlite3_bind_int(stmt, 4, month) == SQLITE_OK;
    if (ok && sqlite3_step(stmt) == SQLITE_ROW) {
        *previous = sqlite3_column_double(stmt, 0);
    } else {
        sqlite3_finalize(stmt);
        stmt = NULL;
        if (sqlite3_prepare_v2(database,
            "SELECT initial_reading FROM households WHERE id=?", -1,
            &stmt, NULL) != SQLITE_OK) {
            set_sqlite_error(); return false;
        }
        ok = bind_text(stmt, 1, household_id);
        if (ok && sqlite3_step(stmt) == SQLITE_ROW)
            *previous = sqlite3_column_double(stmt, 0);
        else ok = false;
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool db_reading_exists(const char *household_id, int month, int year) {
    if (!database || !household_id) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "SELECT 1 FROM meter_readings WHERE household_id=? AND month=? AND year=?",
        -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool exists = bind_text(stmt, 1, household_id) &&
                  sqlite3_bind_int(stmt, 2, month) == SQLITE_OK &&
                  sqlite3_bind_int(stmt, 3, year) == SQLITE_OK &&
                  sqlite3_step(stmt) == SQLITE_ROW;
    sqlite3_finalize(stmt);
    return exists;
}

bool db_reading_add(const char *household_id, int month, int year,
                    double current_reading, const char *date) {
    if (!database || !household_id || !core_valid_period(month, year) ||
        !core_valid_reading(current_reading)) return false;
    double previous = 0.0;
    if (!db_reading_previous(household_id, month, year, &previous)) return false;
    double consumption = core_calculate_consumption(previous, current_reading);
    if (consumption < 0.0) {
        set_error("Current reading cannot be lower than previous reading");
        return false;
    }
    const char *sql =
        "INSERT INTO meter_readings(household_id,month,year,previous_reading,"
        "current_reading,consumption,reading_date) VALUES(?,?,?,?,?,?,?)";
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, household_id) &&
              sqlite3_bind_int(stmt, 2, month) == SQLITE_OK &&
              sqlite3_bind_int(stmt, 3, year) == SQLITE_OK &&
              sqlite3_bind_double(stmt, 4, previous) == SQLITE_OK &&
              sqlite3_bind_double(stmt, 5, current_reading) == SQLITE_OK &&
              sqlite3_bind_double(stmt, 6, consumption) == SQLITE_OK &&
              bind_text(stmt, 7, date) && step_done(stmt);
    sqlite3_finalize(stmt);
    if (ok) db_alert_refresh(setting_double("alert_threshold", 50.0));
    return ok;
}

bool db_reading_update(int id, double current_reading, const char *date) {
    if (!database || id <= 0 || !core_valid_reading(current_reading)) return false;
    sqlite3_stmt *find = NULL;
    if (sqlite3_prepare_v2(database,
        "SELECT household_id,month,year,previous_reading FROM meter_readings "
        "WHERE id=?", -1, &find, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = sqlite3_bind_int(find, 1, id) == SQLITE_OK &&
              sqlite3_step(find) == SQLITE_ROW;
    if (!ok) {
        sqlite3_finalize(find); return false;
    }
    char household_id[32];
    snprintf(household_id, sizeof(household_id), "%s",
             sqlite3_column_text(find, 0));
    int month = sqlite3_column_int(find, 1);
    int year = sqlite3_column_int(find, 2);
    double previous = sqlite3_column_double(find, 3);
    sqlite3_finalize(find);
    double consumption = core_calculate_consumption(previous, current_reading);
    if (consumption < 0.0) {
        set_error("Current reading cannot be lower than previous reading");
        return false;
    }
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "UPDATE meter_readings SET current_reading=?,consumption=?,reading_date=? "
        "WHERE id=?", -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    ok = sqlite3_bind_double(stmt, 1, current_reading) == SQLITE_OK &&
         sqlite3_bind_double(stmt, 2, consumption) == SQLITE_OK &&
         bind_text(stmt, 3, date) &&
         sqlite3_bind_int(stmt, 4, id) == SQLITE_OK && step_done(stmt);
    sqlite3_finalize(stmt);
    if (ok) {
        db_alert_refresh(setting_double("alert_threshold", 50.0));
        db_bill_generate(household_id, month, year);
    }
    return ok;
}

bool db_reading_delete(int id) {
    if (!database || id <= 0) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "DELETE FROM meter_readings WHERE id=?", -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, id) == SQLITE_OK && step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

int db_reading_list(MeterReading *rows, int capacity, const char *search) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT r.id,r.household_id,h.owner_name,r.month,r.year,"
        "r.previous_reading,r.current_reading,r.consumption,r.reading_date "
        "FROM meter_readings r JOIN households h ON h.id=r.household_id "
        "WHERE (?='' OR r.household_id LIKE '%'||?||'%' "
        "OR h.owner_name LIKE '%'||?||'%') "
        "ORDER BY r.year DESC,r.month DESC,r.household_id";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    const char *term = search ? search : "";
    for (int i = 1; i <= 4; ++i) bind_text(stmt, i, term);
    int count = 0;
    while (count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        MeterReading *r = &rows[count++];
        r->id = sqlite3_column_int(stmt, 0);
        snprintf(r->household_id, sizeof(r->household_id), "%s",
                 sqlite3_column_text(stmt, 1));
        snprintf(r->owner, sizeof(r->owner), "%s", sqlite3_column_text(stmt, 2));
        r->month = sqlite3_column_int(stmt, 3);
        r->year = sqlite3_column_int(stmt, 4);
        r->previous_reading = sqlite3_column_double(stmt, 5);
        r->current_reading = sqlite3_column_double(stmt, 6);
        r->consumption = sqlite3_column_double(stmt, 7);
        snprintf(r->reading_date, sizeof(r->reading_date), "%s",
                 sqlite3_column_text(stmt, 8));
    }
    sqlite3_finalize(stmt);
    return count;
}

bool db_bill_generate(const char *household_id, int month, int year) {
    if (!database || !household_id || !core_valid_period(month, year)) return false;
    sqlite3_stmt *read = NULL;
    if (sqlite3_prepare_v2(database,
        "SELECT consumption FROM meter_readings "
        "WHERE household_id=? AND month=? AND year=?", -1, &read, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(read, 1, household_id) &&
              sqlite3_bind_int(read, 2, month) == SQLITE_OK &&
              sqlite3_bind_int(read, 3, year) == SQLITE_OK &&
              sqlite3_step(read) == SQLITE_ROW;
    if (!ok) {
        sqlite3_finalize(read);
        set_error("No meter reading exists for this billing period");
        return false;
    }
    double consumption = sqlite3_column_double(read, 0);
    sqlite3_finalize(read);
    double amount = core_calculate_bill(
        consumption, setting_double("tier1_rate", 1.50),
        setting_double("tier2_rate", 2.50), setting_double("tier3_rate", 4.00),
        setting_double("tier1_limit", 20.0),
        setting_double("tier2_limit", 50.0));
    char bill_number[40];
    snprintf(bill_number, sizeof(bill_number), "AF-%04d%02d-%s", year, month,
             household_id);
    char date[20];
    now_text(date, sizeof(date));
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "INSERT INTO bills(bill_number,household_id,month,year,"
        "consumption,amount,payment_status,created_at) VALUES(?,?,?,?,?,?,?,?) "
        "ON CONFLICT(household_id,month,year) DO UPDATE SET "
        "consumption=excluded.consumption,amount=excluded.amount",
        -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    ok = bind_text(stmt, 1, bill_number) &&
         bind_text(stmt, 2, household_id) &&
         sqlite3_bind_int(stmt, 3, month) == SQLITE_OK &&
         sqlite3_bind_int(stmt, 4, year) == SQLITE_OK &&
         sqlite3_bind_double(stmt, 5, consumption) == SQLITE_OK &&
         sqlite3_bind_double(stmt, 6, amount) == SQLITE_OK &&
         bind_text(stmt, 7, "Unpaid") && bind_text(stmt, 8, date) &&
         step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_payment_record(int bill_id, double amount, const char *method) {
    if (!database || bill_id <= 0 || amount <= 0.0 || !method) return false;
    char date[20];
    now_text(date, sizeof(date));
    sqlite3_exec(database, "BEGIN IMMEDIATE", NULL, NULL, NULL);
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "INSERT INTO payments(bill_id,amount,payment_date,payment_method)"
        " VALUES(?,?,?,?)", -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
        return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, bill_id) == SQLITE_OK &&
              sqlite3_bind_double(stmt, 2, amount) == SQLITE_OK &&
              bind_text(stmt, 3, date) && bind_text(stmt, 4, method) &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    if (!ok) {
        sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
        return false;
    }
    sqlite3_stmt *sum = NULL;
    if (sqlite3_prepare_v2(database,
        "SELECT b.amount,COALESCE(SUM(p.amount),0) FROM bills b "
        "LEFT JOIN payments p ON p.bill_id=b.id WHERE b.id=? GROUP BY b.id",
        -1, &sum, NULL) != SQLITE_OK) {
        set_sqlite_error(); sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
        return false;
    }
    ok = sqlite3_bind_int(sum, 1, bill_id) == SQLITE_OK &&
         sqlite3_step(sum) == SQLITE_ROW;
    double bill_amount = ok ? sqlite3_column_double(sum, 0) : 0.0;
    double paid = ok ? sqlite3_column_double(sum, 1) : 0.0;
    sqlite3_finalize(sum);
    const char *status = paid >= bill_amount ? "Paid" : "Partially Paid";
    sqlite3_stmt *update = NULL;
    if (ok && sqlite3_prepare_v2(database,
        "UPDATE bills SET payment_status=? WHERE id=?", -1,
        &update, NULL) == SQLITE_OK) {
        ok = bind_text(update, 1, status) &&
             sqlite3_bind_int(update, 2, bill_id) == SQLITE_OK &&
             step_done(update);
        sqlite3_finalize(update);
    } else ok = false;
    if (ok) sqlite3_exec(database, "COMMIT", NULL, NULL, NULL);
    else sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
    return ok;
}

bool db_bill_delete(int bill_id) {
    if (!database || bill_id <= 0) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "DELETE FROM bills WHERE id=?", -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, bill_id) == SQLITE_OK && step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

int db_bill_list(Bill *rows, int capacity, const char *search) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT b.id,b.bill_number,b.household_id,h.owner_name,b.month,b.year,"
        "b.consumption,b.amount,COALESCE(SUM(p.amount),0),b.payment_status,"
        "b.created_at FROM bills b JOIN households h ON h.id=b.household_id "
        "LEFT JOIN payments p ON p.bill_id=b.id "
        "WHERE (?='' OR b.bill_number LIKE '%'||?||'%' "
        "OR b.household_id LIKE '%'||?||'%' OR h.owner_name LIKE '%'||?||'%') "
        "GROUP BY b.id ORDER BY b.year DESC,b.month DESC,b.bill_number";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    const char *term = search ? search : "";
    for (int i = 1; i <= 5; ++i) bind_text(stmt, i, term);
    int count = 0;
    while (count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        Bill *r = &rows[count++];
        r->id = sqlite3_column_int(stmt, 0);
        snprintf(r->bill_number, sizeof(r->bill_number), "%s",
                 sqlite3_column_text(stmt, 1));
        snprintf(r->household_id, sizeof(r->household_id), "%s",
                 sqlite3_column_text(stmt, 2));
        snprintf(r->owner, sizeof(r->owner), "%s", sqlite3_column_text(stmt, 3));
        r->month = sqlite3_column_int(stmt, 4);
        r->year = sqlite3_column_int(stmt, 5);
        r->consumption = sqlite3_column_double(stmt, 6);
        r->amount = sqlite3_column_double(stmt, 7);
        r->paid = sqlite3_column_double(stmt, 8);
        snprintf(r->status, sizeof(r->status), "%s", sqlite3_column_text(stmt, 9));
        snprintf(r->created_at, sizeof(r->created_at), "%s",
                 sqlite3_column_text(stmt, 10));
    }
    sqlite3_finalize(stmt);
    return count;
}

bool db_dashboard_stats(DashboardStats *stats, int month, int year) {
    if (!database || !stats) return false;
    memset(stats, 0, sizeof(*stats));
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT (SELECT COUNT(*) FROM households),"
        "(SELECT COUNT(*) FROM meter_readings),"
        "(SELECT COUNT(*) FROM bills),"
        "(SELECT COUNT(*) FROM bills WHERE payment_status!='Paid'),"
        "(SELECT COUNT(*) FROM alerts WHERE status!='Reviewed'),"
        "(SELECT COALESCE(SUM(consumption),0) FROM meter_readings "
        "WHERE month=? AND year=?),"
        "(SELECT COALESCE(SUM(amount),0) FROM bills WHERE month=? AND year=?),"
        "(SELECT COALESCE(AVG(consumption),0) FROM meter_readings "
        "WHERE month=? AND year=?)";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    sqlite3_bind_int(stmt, 1, month);
    sqlite3_bind_int(stmt, 2, year);
    sqlite3_bind_int(stmt, 3, month);
    sqlite3_bind_int(stmt, 4, year);
    sqlite3_bind_int(stmt, 5, month);
    sqlite3_bind_int(stmt, 6, year);
    bool ok = sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) {
        stats->household_count = sqlite3_column_int(stmt, 0);
        stats->reading_count = sqlite3_column_int(stmt, 1);
        stats->bill_count = sqlite3_column_int(stmt, 2);
        stats->unpaid_bills = sqlite3_column_int(stmt, 3);
        stats->alert_count = sqlite3_column_int(stmt, 4);
        stats->month_consumption = sqlite3_column_double(stmt, 5);
        stats->month_revenue = sqlite3_column_double(stmt, 6);
        stats->average_consumption = sqlite3_column_double(stmt, 7);
    }
    sqlite3_finalize(stmt);
    return ok;
}

bool db_alert_refresh(double threshold) {
    if (!database) return false;
    sqlite3_exec(database, "BEGIN", NULL, NULL, NULL);
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "INSERT INTO alerts(household_id,month,year,consumption,threshold,"
        "status,created_at) "
        "SELECT household_id,month,year,consumption,?,"
        "'New',date('now') FROM meter_readings WHERE consumption>? "
        "ON CONFLICT(household_id,month,year) DO UPDATE SET "
        "consumption=excluded.consumption,threshold=excluded.threshold,"
        "status=CASE WHEN alerts.status='Reviewed' THEN 'Reviewed' ELSE 'New' END";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); sqlite3_exec(database, "ROLLBACK", NULL, NULL, NULL);
        return false;
    }
    bool ok = sqlite3_bind_double(stmt, 1, threshold) == SQLITE_OK &&
              sqlite3_bind_double(stmt, 2, threshold) == SQLITE_OK &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    if (ok) {
        sqlite3_stmt *delete = NULL;
        sqlite3_prepare_v2(database,
            "DELETE FROM alerts WHERE NOT EXISTS("
            "SELECT 1 FROM meter_readings r WHERE "
            "r.household_id=alerts.household_id AND r.month=alerts.month "
            "AND r.year=alerts.year AND r.consumption>alerts.threshold)",
            -1, &delete, NULL);
        if (delete) {
            ok = step_done(delete);
            sqlite3_finalize(delete);
        }
    }
    sqlite3_exec(database, ok ? "COMMIT" : "ROLLBACK", NULL, NULL, NULL);
    return ok;
}

int db_alert_list(Alert *rows, int capacity) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT a.id,a.household_id,h.owner_name,a.month,a.year,a.consumption,"
        "a.threshold,a.status,a.created_at FROM alerts a "
        "JOIN households h ON h.id=a.household_id ORDER BY a.year DESC,"
        "a.month DESC,a.consumption DESC";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    int count = 0;
    while (count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        Alert *r = &rows[count++];
        r->id = sqlite3_column_int(stmt, 0);
        snprintf(r->household_id, sizeof(r->household_id), "%s",
                 sqlite3_column_text(stmt, 1));
        snprintf(r->owner, sizeof(r->owner), "%s", sqlite3_column_text(stmt, 2));
        r->month = sqlite3_column_int(stmt, 3);
        r->year = sqlite3_column_int(stmt, 4);
        r->consumption = sqlite3_column_double(stmt, 5);
        r->threshold = sqlite3_column_double(stmt, 6);
        snprintf(r->status, sizeof(r->status), "%s", sqlite3_column_text(stmt, 7));
        snprintf(r->created_at, sizeof(r->created_at), "%s",
                 sqlite3_column_text(stmt, 8));
    }
    sqlite3_finalize(stmt);
    return count;
}

bool db_alert_review(int id) {
    if (!database || id <= 0) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "UPDATE alerts SET status='Reviewed' WHERE id=?", -1,
        &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = sqlite3_bind_int(stmt, 1, id) == SQLITE_OK && step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

bool db_setting_get(const char *key, char *value, int capacity) {
    if (!database || !key || !value || capacity <= 0) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "SELECT setting_value FROM settings WHERE setting_key=?", -1,
        &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, key) && sqlite3_step(stmt) == SQLITE_ROW;
    if (ok) snprintf(value, (size_t)capacity, "%s", sqlite3_column_text(stmt, 0));
    sqlite3_finalize(stmt);
    return ok;
}

bool db_setting_set(const char *key, const char *value) {
    if (!database || !key || !value) return false;
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(database,
        "INSERT INTO settings(setting_key,setting_value) VALUES(?,?) "
        "ON CONFLICT(setting_key) DO UPDATE SET setting_value=excluded.setting_value",
        -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return false;
    }
    bool ok = bind_text(stmt, 1, key) && bind_text(stmt, 2, value) &&
              step_done(stmt);
    sqlite3_finalize(stmt);
    return ok;
}

int db_monthly_values(MonthlyValue *rows, int capacity, int year) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT month,SUM(consumption),COALESCE((SELECT SUM(amount) FROM bills "
        "b WHERE b.month=r.month AND b.year=r.year),0) FROM meter_readings r "
        "WHERE year=? GROUP BY month ORDER BY month";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    bool ok = sqlite3_bind_int(stmt, 1, year) == SQLITE_OK;
    int count = 0;
    while (ok && count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        rows[count].month = sqlite3_column_int(stmt, 0);
        rows[count].consumption = sqlite3_column_double(stmt, 1);
        rows[count].amount = sqlite3_column_double(stmt, 2);
        ++count;
    }
    sqlite3_finalize(stmt);
    return count;
}

int db_report_rows(ReportRow *rows, int capacity, int month, int year,
                   const char *search) {
    if (!database || !rows || capacity <= 0) return 0;
    sqlite3_stmt *stmt = NULL;
    const char *sql =
        "SELECT r.id,r.household_id,h.owner_name,r.month,r.year,r.consumption,"
        "COALESCE(b.amount,0),COALESCE(SUM(p.amount),0),"
        "COALESCE(b.payment_status,'No Bill') "
        "FROM meter_readings r JOIN households h ON h.id=r.household_id "
        "LEFT JOIN bills b ON b.household_id=r.household_id "
        "AND b.month=r.month AND b.year=r.year "
        "LEFT JOIN payments p ON p.bill_id=b.id "
        "WHERE (?=0 OR r.month=?) AND (?=0 OR r.year=?) "
        "AND (?='' OR r.household_id LIKE '%'||?||'%' "
        "OR h.owner_name LIKE '%'||?||'%') "
        "GROUP BY r.id ORDER BY r.year DESC,r.month DESC,r.household_id";
    if (sqlite3_prepare_v2(database, sql, -1, &stmt, NULL) != SQLITE_OK) {
        set_sqlite_error(); return 0;
    }
    const char *term = search ? search : "";
    sqlite3_bind_int(stmt, 1, month);
    sqlite3_bind_int(stmt, 2, month);
    sqlite3_bind_int(stmt, 3, year);
    sqlite3_bind_int(stmt, 4, year);
    bind_text(stmt, 5, term);
    bind_text(stmt, 6, term);
    bind_text(stmt, 7, term);
    int count = 0;
    while (count < capacity && sqlite3_step(stmt) == SQLITE_ROW) {
        ReportRow *r = &rows[count++];
        r->id = sqlite3_column_int(stmt, 0);
        snprintf(r->household_id, sizeof(r->household_id), "%s",
                 sqlite3_column_text(stmt, 1));
        snprintf(r->owner, sizeof(r->owner), "%s", sqlite3_column_text(stmt, 2));
        r->month = sqlite3_column_int(stmt, 3);
        r->year = sqlite3_column_int(stmt, 4);
        r->consumption = sqlite3_column_double(stmt, 5);
        r->amount = sqlite3_column_double(stmt, 6);
        r->paid = sqlite3_column_double(stmt, 7);
        snprintf(r->status, sizeof(r->status), "%s", sqlite3_column_text(stmt, 8));
    }
    sqlite3_finalize(stmt);
    return count;
}

bool db_export_csv(const char *path, int month, int year) {
    if (!path) return false;
    ReportRow rows[1000];
    int count = db_report_rows(rows, 1000, month, year, "");
    FILE *file = fopen(path, "wb");
    if (!file) {
        set_error("Cannot open CSV output");
        return false;
    }
    fprintf(file, "Household,Owner,Month,Year,Consumption,Amount,Paid,Status\n");
    for (int i = 0; i < count; ++i) {
        fprintf(file, "%s,%s,%d,%d,%.2f,%.2f,%.2f,%s\n",
                rows[i].household_id, rows[i].owner, rows[i].month, rows[i].year,
                rows[i].consumption, rows[i].amount, rows[i].paid, rows[i].status);
    }
    fclose(file);
    return true;
}
