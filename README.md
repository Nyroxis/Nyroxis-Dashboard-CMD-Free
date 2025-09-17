# Nyroxis Agent — Community Edition (Free)

A lightweight Windows tray agent that monitors common security signals and writes structured events into a local SQLite database at `%APPDATA%\.nyroxis\siem_logs.db`.

**Status:** Public preview

## Features
- Process monitor (flags shells and suspicious commandlines)
- Memory usage watcher
- Network connections (first‑seen remote IPs)
- Registry autoruns (HKCU/HKLM Run & RunOnce)
- Startup folder watcher
- USB attach events
- Home directory file‑create watcher (recursive)
- System tray controls (Start / Pause / About)

## Requirements
- Windows 10/11
- Python 3.9+
- Packages: see `requirements.txt`

## Quick Start (dev)
```powershell
python -m venv .venv
. .venv/Scripts/Activate.ps1
pip install -r requirements.txt
python Nyroxis_Agent_Free.py
```

## Output database
The agent creates (if missing) and appends to:
```
%APPDATA%\.nyroxis\siem_logs.db
```
Schema:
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

## Language file
Minimal strings live in `lang.json`. To preselect a language, create `%APPDATA%\.nyroxis\lang.cfg` with:
```json
{"lang": "en"}
```
Supported keys: `about_title`, `about_message` (fallbacks are built‑in if the file is missing).

## Build a portable EXE (PyInstaller)
```powershell
pyinstaller --noconsole --onefile ^
  --add-data "icons/nyroxis_green.ico;." ^
  --add-data "icons/nyroxis_red.ico;." ^
  --add-data "lang.json;." ^
  Nyroxis_Agent_Free.py
```
The EXE will be under `dist/`. Icons are bundled and accessed via `_MEIPASS` at runtime.

## Privacy & scope
- All telemetry is **local only** to the SQLite DB. No data is exfiltrated.
- This Community Edition is intended for personal, non‑commercial use.

## License
See `LICENSE` (Nyroxis Community Edition License – Non‑Commercial).

## Trademark
Nyroxis® is a registered trademark (FR/EU).

## Roadmap (public)
- Tunable rules & thresholds
- Export to CSV/PDF
- Optional remote dashboard (opt‑in)

## Credits
© 2025 Nyroxis. All rights reserved.
