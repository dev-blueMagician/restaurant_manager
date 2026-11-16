# Restaurant Manager

A back-office desktop app for one restaurant manager on one Windows PC. It covers:

- ingredients and stock, with a ledger that can't be edited and weighted average cost
- suppliers, catalogues, purchase orders, deliveries and returns, in more than one currency
- menu, recipes, prep recipes and costing, and the daily sales sheet
- payables, payments, expenses and supplier statements
- reports, with the dashboard, charts, CSV and PDF
- backups and restore, and the audit log.

It is written in C++11 with Qt 5 Widgets and SQLite, and has no network code. A licence key ties each copy to one
PC; keys come from a separate vendor-only program, `RMKeygen.exe`.

The full specification, including the data model and the build order, is
[docs/REQUIREMENTS.md](docs/REQUIREMENTS.md). Notes for working on the code are in [CLAUDE.md](CLAUDE.md).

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
| `tests` | QtTest programs: the rules, the database, the licence and every screen |
| `3rdparty/monocypher` | Monocypher 4.0.2, the only source of cryptography |
| `tools` | `package.ps1`, which makes the release zip |
| `docs` | The requirements, and the README and notices that go in the release |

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

The build downloads nothing: Monocypher is in the repository, and SQLite comes with Qt. Once the PC has the three
things below, everything works offline: building, testing, running the app, issuing development licence keys and
making the release. Get them while you are online, or copy them from the existing development PC.

1. **Qt 5.12.12 with MinGW 7.3, 64-bit, in `C:\Qt`.** Either:
   - **Copy `C:\Qt` from the existing development PC** to `C:\Qt` on the new one (about 5.5 GB: Qt is
     `5.12.12\mingw73_64`, and the compiler is `Tools\mingw730_64`). It already has the two hand fixes
     described in CLAUDE.md: `bin\qt.conf` and the edited `mkspecs\qconfig.pri`. It is many small files, so zip
     it, copy the zip, and unzip it there; that is much quicker.
   - **Or install it** with Qt's offline installer for 5.12.12 (`qt-opensource-windows-x86-5.12.12.exe`, from
     the Qt download archive), choosing "MinGW 7.3.0 64-bit" and the MinGW 7.3.0 64-bit tool. A normal install
     shouldn't need the hand fixes.

   Keep it at `C:\Qt`: the commands here and in CLAUDE.md, and the defaults of `tools\package.ps1`, use that
   path. Elsewhere, change the `PATH` line above and pass `-Qt` and `-MinGW` to `package.ps1`.
2. **Git for Windows**, which also gives Git Bash for the commands above. The development PC has Git 2.54.
3. **The repository.** Without internet, GitHub can't be reached, so bring it on a USB stick. Either:
   - copy the project folder with its hidden `.git` folder (`build` and `dist` can be left out), or
   - make one file with `git bundle create restaurant_manager.bundle --all` and run
     `git clone restaurant_manager.bundle restaurant_manager` on the new PC.

   Push the new commits when you are online again.

PowerShell 5.1, which `tools\package.ps1` uses, comes with Windows. Python, CMake, Visual Studio and Qt Creator
aren't needed; any text editor works.

Then build and run the tests as above. Every test should pass: the tests use their own key pair, so they don't
need a licence. To run the app itself, the new PC needs its own licence key, because the key is tied to the
machine code. Start `build\bin\RMKeygen.exe`, choose **Open key file...**, and pick
`RMKeygen\vendor_private.key` from the repository. Then issue a key for the machine code that the app shows,
using the passphrase in [RMKeygen/README.md](RMKeygen/README.md). Set `RESTAURANT_DATA_DIR` to a scratch folder
so test data stays apart, as described below.

Claude Code needs an internet connection, so on an offline PC changes are made by hand. CLAUDE.md,
docs/REQUIREMENTS.md and this README hold what is needed to pick the work up again.

## Running a development build

The data folder is `%APPDATA%\RestaurantManager`, unless the `RESTAURANT_DATA_DIR` environment variable names
another one. To try the app without touching real data:

```sh
RESTAURANT_DATA_DIR="$HOME/rm-demo" build/bin/RestaurantManager.exe
```

Activate with a key from RMKeygen for the machine code shown, complete the first run setup, then go to
**Settings > Backup > Load demo data**. That fills an empty database with two months of example suppliers,
deliveries, sales, a stock count, payments and expenses.

## Making the release

```powershell
powershell -ExecutionPolicy Bypass -File tools\package.ps1
```

This takes `build\bin\RestaurantManager.exe` and makes `dist\RestaurantManager-1.0.0.zip`. The zip holds:

- the program, with the Qt DLLs and plugins that `windeployqt` gathers and the MinGW runtime
- a `qt.conf`
- the README for restaurants (`docs/README-release.txt`)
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
