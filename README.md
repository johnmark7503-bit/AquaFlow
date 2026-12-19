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
  assets/styles/style.css
  resources.rc           Windows executable icon resource
  build_dist.sh          Standalone MinGW64 release packaging
  tests/test_core.c
  tests/test_db.c
  dist/AquaFlow/         Standalone release output
  Makefile
```

User data is stored in `%APPDATA%\AquaFlow`: the SQLite database,
`config\google_oauth.json`, backups, and exported reports. The database and
tables are created automatically on first launch. Existing
`database\aquaflow.db` and `config\google_oauth.json` files beside the
executable are copied into AppData once if the corresponding AppData files do
not already exist.

## Standalone Windows release

Build the distributable from an **MSYS2 MinGW64** shell:

```bash
pacman -S --needed \
  mingw-w64-x86_64-gcc \
  mingw-w64-x86_64-gtk4 \
  mingw-w64-x86_64-sqlite3 \
  mingw-w64-x86_64-json-glib \
  mingw-w64-x86_64-libcurl \
  mingw-w64-x86_64-pkgconf \
  make
make dist
```

The output is `dist/AquaFlow/`, with `bin/aquaflow.exe` and its runtime files.
Copy that folder to the target Windows PC; VS Code and MSYS2 are not required
to run it. `build_dist.sh` uses `ldd` on the application and dynamically loaded
GdkPixbuf/GIO modules, copies non-Windows dependencies, and verifies the
result with the MinGW prefix removed from the runtime search path.

The Windows executable icon is embedded from `resources/aquaflow.ico` by
`resources.rc` and `windres` when the icon file is supplied. The icon is not
currently present in the repository; add the provided `.ico` at that path
before building to embed it. Without it, the release uses the default Windows
application icon.

Normal launches use the Windows GUI subsystem and do not open a console.
Use `--console` or set `AQUAFLOW_DEBUG=1` to enable debug output.

## MSYS2 MinGW64 development setup

Install MSYS2, open **MSYS2 MinGW64**, and install the packages above. Build
and run from that terminal with `make` and `./AquaFlow.exe`. Use `make dist`
for a standalone folder release.

## VS Code setup

1. Open the project folder in VS Code.
2. Install the C/C++ extension.
3. Open a **MSYS2 MinGW64** terminal in VS Code.
4. Build with `make`.
5. Use `gcc`/`pkg-config` from the MSYS2 MinGW64 environment.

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
make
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

Use the MinGW64 `gcc.exe` and `pkg-config.exe` from an MSYS2 MinGW64 shell.

## Functional behavior

- Household registration/edit/delete is persistent and validated.
- Meter readings calculate consumption from the previous cumulative reading.
- Duplicate household-period readings are rejected by the database.
- Bills use configurable progressive tariffs and prevent duplicate bills.
- Payments update Paid or Partially Paid status.
- Dashboard and charts query SQLite in real time.
- Alerts are generated from readings above the configured threshold.
- Reports export under `%APPDATA%\AquaFlow\exports`.
- Settings create SQLite backups under `%APPDATA%\AquaFlow\backups`.

## Database safety

SQLite foreign keys are enabled. Data-changing operations use prepared
statements and transactions where required. Backup uses SQLite's online
backup API, so the database can be copied while the application is running.

## Google login setup

1. Create a project in Google Cloud Console.
2. Configure the OAuth consent screen for an External or Internal app.
3. Create an OAuth client of type **Desktop app**.
4. Download the Desktop OAuth client JSON and save it as
   `%APPDATA%\AquaFlow\config\google_oauth.json`.
5. Keep the downloaded `installed` object and its client ID, client secret,
   `auth_uri`, and `token_uri`.
6. Keep `google_oauth.json` private; it is excluded by `.gitignore`.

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

## Database runtime

AquaFlow uses SQLite, not MySQL or PostgreSQL. The SQLite runtime DLL is
bundled with the standalone release when dynamically linked. No separate
database server or database installation is required.
