# Restaurant Manager

A back-office desktop app for one restaurant on one Windows PC. It covers:

- bills for each table or customer, in three currencies, which make up the day's sales and take the stock the
  recipes use
- customers who eat on account, their payments in any of the three currencies, balances and statements
- rooms and tables
- admins and clerks, each signing in with their own password
- ingredients and stock, with a ledger that can't be edited and weighted average cost
- suppliers, catalogues, purchase orders, deliveries and returns, in more than one currency
- menu, recipes, prep recipes and costing
- payables, payments, expenses and supplier statements
- reports, with the dashboard, charts, CSV and PDF
- backups and restore, and the audit log.

It is written in C++11 with Qt 5 Widgets and SQLite, and has no network code. A licence key ties each copy to one
PC; keys come from a separate vendor-only program, `RMKeygen.exe`.

| Document | What it is for |
| --- | --- |
| [docs/SETUP.md](docs/SETUP.md) | Step by step: preparing a PC, building, testing, running the app, the key generator and the release |
| [docs/GLOSSARY.md](docs/GLOSSARY.md) | The business and accounting words the app uses, in plain language |
| [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) | The full specification, including the data model and the build order |
| [docs/UI-DESIGN.md](docs/UI-DESIGN.md) | How the screens look and behave |
| [CLAUDE.md](CLAUDE.md) | Notes for working on the code |

## Before giving it to a restaurant

`src/core/licence/vendorpublickey.h` holds the public half of a **mock** vendor key pair, made for development.
Its private key file, passphrase and log are committed in [RMKeygen/](RMKeygen/README.md), so anyone who can read
the repository can issue licence keys for this build. Replace it first:

1. Start `RMKeygen.exe` and choose **Create new key pair**. Choose a long passphrase and keep the key file and
   passphrase safe, away from the repository. Never commit the real key file or its log (`issued_keys.csv`);
   `.gitignore` excludes them everywhere except the mock pair's folder, `RMKeygen/`.
2. Put the public key line that RMKeygen shows into `vendorpublickey.h`, rebuild, and run the tests.
3. Make the release (below). Keys issued with the mock key pair stop working.

## Repository layout

| Folder | What it holds |
| --- | --- |
| `src/core` | Every rule, check, conversion and audit entry (the `rmcore` library, no widgets) |
| `src/app` | The screens and dialogs (the `rmapp` library) |
| `src/main` | `RestaurantManager.exe` |
| `keygen` | `RMKeygen.exe`, the vendor's licence key and reset code generator |
| `RMKeygen` | The mock development key pair and its log, for development only |
| `resources` | The texts the app shows (`texts/en.json`) and its fonts (`theme.json`) |
| `tests` | QtTest programs: the rules, the database, the licence and every screen |
| `3rdparty/monocypher` | Monocypher 4.0.2, the only source of cryptography |
| `tools` | `package.ps1`, which makes the release zip |
| `docs` | The guides above, and the README and notices that go in the release |

## Building

You need Qt 5.12 with MinGW 7.3, 64-bit (Qt Widgets, Qt SQL with SQLite, and Qt Print Support). The project is
built with qmake, not CMake. In Git Bash:

```sh
export PATH="/c/Qt/Tools/mingw730_64/bin:/c/Qt/5.12.12/mingw73_64/bin:$PATH"
mkdir -p build && cd build
qmake ../restaurant_manager.pro
mingw32-make -j8
mingw32-make check TESTARGS="-o result.txt,txt"
```

Programs go to `build/bin`, and each test program writes its results to `build/tests/<test>/result.txt`.
CLAUDE.md explains the quirks of the Qt install on the development PC.

## Setting up another PC, including one without internet

The build downloads nothing: Monocypher is in the repository, and SQLite comes with Qt. A PC needs three things,
which can all be brought on a USB stick:

1. Qt 5.12.12 with MinGW 7.3, 64-bit, in `C:\Qt`. Copying `C:\Qt` from the development PC is easiest: it already
   has the two hand fixes CLAUDE.md describes.
2. Git for Windows.
3. The repository, with its `.git` folder, or as a `git bundle`.

[docs/SETUP.md](docs/SETUP.md) gives every step. Each PC that runs the app needs its own licence key; SETUP.md,
section 6, and [RMKeygen/README.md](RMKeygen/README.md) explain how to make one with the mock key file, offline.

Claude Code needs an internet connection, so on an offline PC changes are made by hand. CLAUDE.md,
docs/REQUIREMENTS.md and the guides above hold what is needed to pick the work up again.

## Running a development build

The data folder is `%APPDATA%\RestaurantManager`, unless the `RESTAURANT_DATA_DIR` environment variable names
another one. To try the app without touching real data:

```sh
RESTAURANT_DATA_DIR="$HOME/rm-demo" build/bin/RestaurantManager.exe
```

Activate with a key from RMKeygen for the machine code shown (see
[RMKeygen/README.md](RMKeygen/README.md)), complete the first run setup, then go to
**Settings > Backup > Load demo data**. That fills an empty database with two months of example suppliers,
deliveries, bills in three currencies, customers and their payments, rooms and tables, a stock count, supplier
payments and expenses. It also adds a clerk, username `clerk` and the mock password `noodles 2026`, to see what a
clerk sees.

## Making the release

```powershell
powershell -ExecutionPolicy Bypass -File tools\package.ps1
```

This takes `build\bin\RestaurantManager.exe` and makes `dist\RestaurantManager-2.0.0.zip`. The zip holds:

- the program, with the Qt DLLs and plugins that `windeployqt` gathers and the MinGW runtime
- a `qt.conf`
- `texts\en.json` and `theme.json`, which change the app's wording and fonts without building it again
- the README for restaurants (`docs/README-release.txt`) and the glossary (`docs/GLOSSARY.md`, as `GLOSSARY.txt`)
- the third-party notices, and the LGPL and other licence texts.

RMKeygen and any key files are never included; the script checks this.

## Data safety

- **The database.** Foreign keys, checks and triggers enforce the rules in the database itself: the stock ledger
  and posted records can't be changed, and stock levels always equal the ledger. Every change of more than one
  step is one transaction.
- **Backups.** A backup is made with SQLite's `VACUUM INTO` on the first start each day, and the last 30 are kept.
  The manager can also back up to any folder.
- **Restoring.** A backup is checked first: its schema version, integrity, foreign keys and ledger totals. It is
  then put in place when the app starts again, after the current data has been copied to the backups folder.

## Third-party software

Qt 5.12 (LGPL version 3), SQLite (public domain), the MinGW-w64 and GCC runtimes, and Monocypher (BSD 2-clause or
CC0). See [docs/THIRD-PARTY-NOTICES.txt](docs/THIRD-PARTY-NOTICES.txt).
