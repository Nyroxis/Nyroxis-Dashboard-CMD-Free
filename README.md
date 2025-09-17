# Nyroxis Dashboard (CMD) — Community Edition (Free)

A minimal **Windows command-line dashboard** (C) that reads the local SQLite database produced by
**Nyroxis Agent — Community Edition** and prints a colorized, filterable view of events.

> **Scope:** demo / educational / code exploration  
> **Not for:** production security operations

---

## Highlights
- **Console UI:** colorized `severity`, compact table output
- **Filters:** `--source`, `--severity`, `--since "YYYY-MM-DD HH:MM:SS"`, `--last 10m|2h|1d`
- **Pagination:** `--limit N` (default: 50)
- **CSV export:** `--csv out.csv`
- **Live tail:** `--watch` (auto-refresh)
- **Zero external runtime deps:** statically links to SQLite (`sqlite3.c` + `sqlite3.h`), no DLL required

**Default DB path:** `%APPDATA%\.nyroxis\siem_logs.db`  
**Fallback:** `.\siem_logs.db` if the default path does not exist.

---

## Repository layout (current)
```
Nyroxis-Dashboard-CMD-Free/
├─ Nyroxis_Dashboard_cmd_Free.c
├─ sqlite3.c
├─ sqlite3.h
├─ README.md
└─ LICENSE
```
> Do **not** commit prebuilt binaries (`.exe`, `.dll`). Build locally when needed.

---

## Requirements
- Windows 10/11
- One of:
  - **MSVC** (Visual Studio Build Tools) — use **Developer Command Prompt**
  - **MinGW (GCC)** or **LLVM/Clang** for Windows
- No separate SQLite install needed (we vendor the amalgamation)

---

## Build

### Option A — MSVC (Developer Command Prompt)
```bat
cd Nyroxis-Dashboard-CMD-Free
cl /O2 /W3 /std:c11 ^
  /Fe:nyroxis_dashboard.exe ^
  Nyroxis_Dashboard_cmd_Free.c ^
  sqlite3.c
```

### Option B — MinGW (GCC)
```bash
cd Nyroxis-Dashboard-CMD-Free
gcc -O2 -s -Wall -std=c99   Nyroxis_Dashboard_cmd_Free.c   sqlite3.c   -o nyroxis_dashboard.exe
```

> Output binary: `nyroxis_dashboard.exe`

---

## Usage
```text
nyroxis_dashboard.exe [options]

Options:
  --source SRC             Filter by source (e.g., "process", "network")
  --severity SEV           Filter by severity (string match, e.g., "info", "warning", "error", "critical")
  --limit N                Max rows to print (default: 50)
  --since "YYYY-MM-DD HH:MM:SS"
                           Absolute local timestamp lower bound
  --last 10m|2h|1d         Relative time window (minutes/hours/days)
  --csv out.csv            Export current view to CSV
  --watch                  Live refresh (tail mode)
  --help                   Show help
```

### Examples
```bat
:: Last 2 hours, top 200 rows
nyroxis_dashboard.exe --last 2h --limit 200

:: Only high-severity process events since a timestamp
nyroxis_dashboard.exe --source process --severity critical --since "2025-09-10 09:00:00"

:: Export last 24h to CSV (no watch)
nyroxis_dashboard.exe --last 1d --csv report.csv

:: Follow new rows in real time
nyroxis_dashboard.exe --watch
```

---

## Data model expected
The dashboard reads from a `logs` table like the Nyroxis Agent (Community) creates:

```sql
CREATE TABLE IF NOT EXISTS logs (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  time TEXT,
  source TEXT,
  event TEXT,
  severity TEXT,
  details TEXT
);
```

- **Default DB:** `%APPDATA%\.nyroxis\siem_logs.db`
- **Fallback:** `.\siem_logs.db` if the default path doesn’t exist
- Tip: run the Agent once so the database and schema exist

---

## Troubleshooting
- **`cl` is not recognized** → open **Developer Command Prompt** or install *Visual Studio Build Tools*.
- **`gcc`/`clang` not found** → install MinGW or LLVM and re-open terminal.
- **DB cannot be opened / not found** → ensure the Agent has created the DB; copy it next to the EXE as `siem_logs.db` if needed.
- **Invalid `--since` format** → use exactly `"YYYY-MM-DD HH:MM:SS"` (local time).
- **No colors** → console coloring relies on Windows Console APIs; some terminals may show reduced styling.

---

## Privacy & scope
- Reads a **local** SQLite DB only; **no network exfiltration**.
- This demo is **not hardened** (educational purposes).

---

## License
This dashboard is **free for personal, non-commercial use**. See `LICENSE`.

The SQLite amalgamation (`sqlite3.c/.h`) is **public domain** and retains its own notice.  
Do not misrepresent the origin/authorship of SQLite.

© 2025 Nyroxis — All rights reserved. Nyroxis® is a registered trademark.
