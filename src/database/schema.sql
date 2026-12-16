PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS households (
    id TEXT PRIMARY KEY,
    owner_name TEXT NOT NULL,
    address TEXT NOT NULL,
    contact TEXT NOT NULL DEFAULT '',
    initial_reading REAL NOT NULL DEFAULT 0 CHECK(initial_reading >= 0),
    registration_date TEXT NOT NULL,
    status TEXT NOT NOT NULL DEFAULT 'Active'
);

CREATE TABLE IF NOT EXISTS meter_readings (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    household_id TEXT NOT NULL,
    month INTEGER NOT NULL CHECK(month BETWEEN 1 AND 12),
    year INTEGER NOT NULL CHECK(year BETWEEN 2000 AND 9999),
    previous_reading REAL NOT NOT NULL CHECK(previous_reading >= 0),
    current_reading REAL NOT NULL CHECK(current_reading >= 0),
    consumption REAL NOT NULL CHECK(consumption >= 0),
    reading_date TEXT NOT NULL,
    UNIQUE(household_id, month, year),
    FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS bills (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    bill_number TEXT NOT NULL UNIQUE,
    household_id TEXT NOT NULL,
    month INTEGER NOT NULL CHECK(month BETWEEN 1 AND 12),
    year INTEGER NOT NULL CHECK(year BETWEEN 2000 AND 9999),
    consumption REAL NOT NULL CHECK(consumption >= 0),
    amount REAL NOT NULL CHECK(amount >= 0),
    payment_status TEXT NOT NULL DEFAULT 'Unpaid',
    created_at TEXT NOT NULL,
    UNIQUE(household_id, month, year),
    FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS payments (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    bill_id INTEGER NOT NULL,
    amount REAL NOT NULL CHECK(amount > 0),
    payment_date TEXT NOT NULL,
    payment_method TEXT NOT NULL,
    FOREIGN KEY(bill_id) REFERENCES bills(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS tariffs (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    lower_limit REAL NOT NULL,
    upper_limit REAL NOT NULL,
    rate REAL NOT NULL,
    effective_date TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS alerts (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    household_id TEXT NOT NULL,
    month INTEGER NOT NULL,
    year INTEGER NOT NULL,
    consumption REAL NOT NULL,
    threshold REAL NOT NOT NULL,
    status TEXT NOT NOT NULL DEFAULT 'New',
    created_at TEXT NOT NULL,
    UNIQUE(household_id, month, year),
    FOREIGN KEY(household_id) REFERENCES households(id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS settings (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    setting_key TEXT NOT NULL UNIQUE,
    setting_value TEXT NOT NULL
);

INSERT OR IGNORE INTO settings(setting_key, setting_value) VALUES
('tier1_rate','1.50'),
('tier2_rate','2.50'),
('tier3_rate','4.00'),
('tier1_limit','20'),
('tier2_limit','50'),
('alert_threshold','50'),
('app_name','AquaFlow');
