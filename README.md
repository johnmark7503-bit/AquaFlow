# AquaFlow — Water Consumption Management System

AquaFlow is a native Windows desktop application built with C11, GTK 4 and SQLite3.
It manages households, cumulative meter readings, progressive billing, payments,
analytics, excessive-use alerts, reports, settings and database backups.

## Project layout

```text
AquaFlow/
  src/main.c             Application entry point
  src/app.c              GTK 4 UI and workflows
  src/app.h
  src/db.c / db.h        SQLite persistence and queries
  src/core.c / core.h    Validation and billing calculations
  src/database/schema.sql
  src/styles/style.css
  tests/test_core.c
  tests/test_db.c
  database/              Runtime SQLite database
  exports/               CSV report output
  backups/               SQLite backup output
  Makefile
```

The runtime database is created automatically at `database/aquaflow.db`.
No demonstration data is loaded by the application.

## MSYS2 UCRT64 setup

1. Install [MSYS2](https://www.msys2.org/) and open **MSYS2 UCRT64**.
2. Install the toolchain and libraries:

```bash
pacman -Syu
pacman -S --needed \
  mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-gtk4 \
  mingw-w64-ucrt-x86_64-sqlite3 \
  mingw-w64-ucrt-x86_64-pkgconf \
  make
```

3. Enter the project directory and build:

```bash
cd /d/WaterManagement
make clean
make
```

4. Run:

```bash
./AquaFlow.exe
```

The executable and required DLLs must remain in the UCRT64 environment when
running outside the MSYS2 shell. For a standalone copy, use the UCRT64 DLL
bundle or run from the UCRT64 terminal.

## VS Code setup

1. Open the project folder in VS Code.
2. Install the C/C++ extension.
3. Open a **MSYS2 UCRT64** terminal in VS Code.
4. Build with `make`.
5. Use `gcc`/`pkg-config` from UCRT64; do not use the MinGW64 or MSVC toolchain.

Recommended VS Code task:

```json
{
  "version": "2.0.0",
  "tasks": [
    {
      "label": "Build AquaFlow",
      "type": "shell",
      "command": "make",
      "group": { "kind": "build", "isDefault": true },
      "problemMatcher": "$gcc"
    }
  ]
}
```

## Manual GCC build

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -I src \
  src/main.c src/app.c src/db.c src/core.c \
  -o AquaFlow.exe \
  $(pkg-config --cflags --libs gtk4 sqlite3)
```

## Tests

```bash
make test
```

Tests cover:

- consumption calculation and negative-reading rejection
- progressive tariff calculation
- household ID and period validation
- database initialization and persistence
- household registration
- meter reading and bill generation
- payment status updates

For a direct Windows PowerShell build, use the UCRT64 `gcc.exe` and
`pkg-config.exe` paths and pass the package flags to GCC.

## Functional behavior

- Household registration/edit/delete is persistent and validated.
- Meter readings calculate consumption from the previous cumulative reading.
- Duplicate household-period readings are rejected by the database.
- Bills use configurable progressive tariffs and prevent duplicate bills.
- Payments update Paid or Partially Paid status.
- Dashboard and charts query SQLite in real time.
- Alerts are generated from readings above the configured threshold.
- Reports export to `exports/aquaflow_report.csv`.
- Settings create a SQLite backup in `backups/`.

## Database safety

SQLite foreign keys are enabled. Data-changing operations use prepared
statements and transactions where required. Backup uses SQLite's online
backup API, so the database can be copied while the application is running.

## Google login setup

1. Create a project in Google Cloud Console.
2. Configure the OAuth consent screen for an External or Internal app.
3. Create an OAuth client of type **Desktop app**.
4. Download the Desktop OAuth client JSON and save it as
   `config/google_oauth.json`.
5. Keep the downloaded `installed` object and its client ID, client secret,
   `auth_uri`, and `token_uri`.
6. Keep `config/google_oauth.json` private; it is excluded by `.gitignore`.

Use `config/google_oauth.example.json` as the template:

```json
{
  "installed": {
    "client_id": "YOUR_GOOGLE_DESKTOP_CLIENT_ID.apps.googleusercontent.com",
    "client_secret": "YOUR_GOOGLE_DESKTOP_CLIENT_SECRET",
    "auth_uri": "https://accounts.google.com/o/oauth2/auth",
    "token_uri": "https://oauth2.googleapis.com/token"
  }
}
```
