# Setting up, building, running and issuing keys

This guide takes you through everything step by step, without assuming you have built a program before:

1. [What you need](#1-what-you-need)
2. [Preparing a PC for development](#2-preparing-a-pc-for-development)
3. [Building the program](#3-building-the-program)
4. [Running the tests](#4-running-the-tests)
5. [Running the app](#5-running-the-app)
6. [Using the key generator](#6-using-the-key-generator)
7. [Making the release for a restaurant](#7-making-the-release-for-a-restaurant)
8. [Changing texts and fonts](#8-changing-texts-and-fonts)
9. [When something goes wrong](#9-when-something-goes-wrong)

Words such as *licence key* and *machine code* are explained in [GLOSSARY.md](GLOSSARY.md).

## 1. What you need

- A PC with **Windows 10 or 11, 64-bit**, and about 8 GB of free disk space.
- **Qt 5.12.12 with MinGW 7.3, 64-bit.** Qt is the toolkit the program is written with, and MinGW is the compiler
  that turns the source code into a program. Both live in `C:\Qt`.
- **Git for Windows.** It keeps the history of the source code, and gives you **Git Bash**, the command window
  used below.
- **The repository**: the project folder, with its hidden `.git` folder.

Nothing else is needed: no Visual Studio, no Python and no internet. Any text editor will do for changes;
Notepad++ or Visual Studio Code are easier than Notepad.

## 2. Preparing a PC for development

Do these once on each PC.

### 2.1 Qt and the compiler

Pick one way:

- **Copy them from the PC that already has them (easiest, and works offline).**
  1. On the old PC, right-click `C:\Qt` and choose **Send to > Compressed (zipped) folder**. It is about 5.5 GB,
     with many small files, so this takes a while.
  2. Copy the zip to the new PC, for example on a USB stick.
  3. On the new PC, unzip it so that you get `C:\Qt\5.12.12` and `C:\Qt\Tools`.

  This copy already has two small fixes that this Qt install needed (see CLAUDE.md, "Toolchain").
- **Or install them (needs the installer file).** Run Qt's offline installer for 5.12.12
  (`qt-opensource-windows-x86-5.12.12.exe`, from the Qt download archive). When it asks what to install, tick
  **Qt 5.12.12 > MinGW 7.3.0 64-bit** and **Developer and Designer Tools > MinGW 7.3.0 64-bit**. Install into
  `C:\Qt`.

Keep it in `C:\Qt`: every command in this guide uses that folder.

To check: `C:\Qt\5.12.12\mingw73_64\bin\qmake.exe` and `C:\Qt\Tools\mingw730_64\bin\mingw32-make.exe` should
both exist.

### 2.2 Git for Windows

Run the Git for Windows installer and accept the suggested options. Afterwards, the Start menu has **Git Bash**.

### 2.3 The repository

Pick one way:

- **From GitHub (needs internet).** Open Git Bash and type:

  ```sh
  cd ~/Documents
  git clone <the repository's address> restaurant_manager
  ```

- **From a USB stick (offline).** Copy the whole project folder, including the hidden `.git` folder. The `build`
  and `dist` folders can be left out. To see hidden folders, in File Explorer choose **View > Show > Hidden items**.
- **As one file (offline).** On the old PC, in Git Bash in the project folder, type
  `git bundle create restaurant_manager.bundle --all`. Copy that file over, and on the new PC type
  `git clone restaurant_manager.bundle restaurant_manager`.

The `.git` folder is what lets you see the history, undo changes and send your work back to GitHub later. A copy
without it builds, but it has no history.

## 3. Building the program

1. Open **Git Bash**.
2. Go to the project folder. For example:

   ```sh
   cd ~/Documents/restaurant_manager
   ```

3. Tell this window where Qt and the compiler are. You have to do this again in each new Git Bash window:

   ```sh
   export PATH="/c/Qt/Tools/mingw730_64/bin:/c/Qt/5.12.12/mingw73_64/bin:$PATH"
   ```

4. Build:

   ```sh
   mkdir -p build && cd build
   qmake ../restaurant_manager.pro
   mingw32-make -j8
   ```

   `qmake` prepares the build; `mingw32-make` compiles. The first build takes a few minutes; later ones only
   compile what changed. Lines starting with `g++` scrolling past are normal.

5. It worked if it ends without a line saying `Error`, and these programs exist:
   - `build\bin\RestaurantManager.exe`, the app
   - `build\bin\RMKeygen.exe`, the key generator, which only the vendor uses.

After changing the code, repeat step 4 from the `build` folder (`qmake` is only needed when files are added).

## 4. Running the tests

The tests check every rule and every screen automatically. Run them after each change:

```sh
cd ~/Documents/restaurant_manager/build
mingw32-make check TESTARGS="-o result.txt,txt"
```

Each test program writes its results to `build\tests\<name>\result.txt`. Every line should start with `PASS`; a
`FAIL!` line says which check failed and why. If the command stops with an error, open the `result.txt` files to
see which test failed.

The tests don't need a licence key: they use their own.

## 5. Running the app

### 5.1 Starting it with a separate data folder

The app keeps its data in `%APPDATA%\RestaurantManager`, the restaurant's real data.

**The easy way: double-click `tools\run-dev.cmd`.** Double-clicking `build\bin\RestaurantManager.exe` itself
doesn't work: Windows says "Qt5Core.dll was not found", because a development build has no Qt files beside it.
`run-dev.cmd` adds Qt's folder first, and starts the program on its own data folder,
`%USERPROFILE%\Restaurant Manager dev`, so the real data is never touched. It also copies this PC's licence key
there, so it doesn't ask for one. You can make a desktop shortcut to it: right-click it, **Send to > Desktop**.

**For real use, run the release** made in section 7 (`dist\RestaurantManager-2.0.0\RestaurantManager.exe`): it
carries its own Qt files, so double-clicking it works. It uses the real data folder.

**The command-line way**, from Git Bash, with any folder you like:

```sh
cd ~/Documents/restaurant_manager
RESTAURANT_DATA_DIR="$HOME/rm-demo" build/bin/RestaurantManager.exe
```

The folder is made if it doesn't exist. Delete it to start again from scratch.

### 5.2 The first start

1. **Activation.** The app shows this PC's *machine code*, for example `1GHB9-2GWCQ-EZYSS-S8QQD`. Make a *licence
   key* for it with the key generator ([section 6.2](#62-making-a-licence-key)), paste it in, and press
   **Activate**. The key is saved, and the app won't ask again on this PC.
2. **Set-up.** Enter the restaurant's name, and choose the first admin's username and password. There is no
   currency to choose: the app always has 内货 (元), 外货1 ($) and 外货2 (RMB). Their names and symbols can be
   changed later in **Settings > Currencies**, where the exchange rates of 外货1 and 外货2 are entered too.
3. You are signed in.

### 5.3 Demo data

To look around with example data, go to **Settings > Backup** and press **Load demo data**. It only works on an
empty database. It takes a few seconds and adds:

- two months of suppliers, deliveries, bills, customer payments, stock counts, supplier payments and expenses
- exchange rates for 外货1 (US dollars) and 外货2 (Chinese yuan), a price for each dish in all three currencies,
  and bills and customer payments in each of them
- three rooms with their tables, and four customers who eat on account
- a clerk, to see what a clerk sees: username **clerk**, password **noodles 2026**. This is a made-up password
  for trying the app; never use demo data for a real restaurant.

To sign in as the clerk, press **Sign out** at the top right, then sign in as `clerk`.

### 5.4 Useful keys

Press **F1** in the app, or the **Hotkeys** button, for the full list. The most used:

| Key | What it does |
| --- | --- |
| Ctrl+1 to Ctrl+9, Ctrl+0 | Go to a page |
| Ctrl+N | New (bill, customer, ...) |
| Ctrl+S | Save |
| Ctrl+Enter | Save and start the next one |
| Ctrl+F | Go to the search box |
| Ctrl and + or - | One more or one less, in a number box or on a bill line |
| Typing in a list | Shows only the items that contain what you type |

## 6. Using the key generator

`RMKeygen.exe` is the **vendor's** program: it makes the licence keys that let the app run on one PC, and the
reset codes for forgotten admin passwords. **It never goes to a restaurant.**

It needs a *key file*, protected by a *passphrase*. For development, the repository has a **mock** key file:

- key file: `RMKeygen\vendor_private.key`
- passphrase: `mock-vendor-passphrase-2026`

Keys made with the mock key file only work in development builds. Before the app goes to a restaurant, make a real
key file ([section 6.4](#64-before-the-app-goes-to-a-restaurant-a-real-key-file)).

### 6.1 Opening the key file

1. Start `build\bin\RMKeygen.exe`.
2. Choose **Open key file...** and pick `RMKeygen\vendor_private.key` in the project folder.

### 6.2 Making a licence key

1. Under **Issue**, choose **Licence key, from a machine code**.
2. Paste the machine code the app shows into **Code from the restaurant**.
3. Write a note for the log, such as "Golden Dragon, office PC" or "Laptop, development".
4. Press **Issue**, and give the passphrase when asked.
5. The key appears under **Result**. Press **Copy**, or **Save as file...**.
6. In the app, paste the key into **Licence key**, or press **Load from file...**, then press **Activate**.

Each key works on one PC only. If Windows is reinstalled or the disk replaced, the machine code changes; make a
new key for the new code.

Every key made is written to `issued_keys.csv` next to the key file. For the mock key file, commit that file to
git so the log stays complete.

### 6.3 Making a password reset code

When the only admin has forgotten their password:

1. In the app, on the sign-in screen, the admin presses **Forgot password...**. The app shows a reset request of 30
   characters.
2. In RMKeygen, choose **Password reset code**, paste the request, and tick the box to confirm that you know who is
   asking.
3. Press **Issue** and give the passphrase. Give the code to the admin, who types it into the app with a new
   password.

A clerk who forgets their password asks an admin, who sets a new one in **Settings > Users**.

### 6.4 Before the app goes to a restaurant: a real key file

The mock key file and its passphrase are in the repository, so anyone who can read the repository could make keys.
Before giving the app to any restaurant:

1. In RMKeygen, choose **Create new key pair**. Choose a long passphrase that only you know.
2. RMKeygen saves the new key file in `Documents\RMKeygen`, outside the repository. Keep it there, and keep a copy
   in a safe place: without it, no new keys can be made for that release. **Never put it in the repository.**
3. RMKeygen shows a public key line. Put it into `src\core\licence\vendorpublickey.h` in place of the mock one.
4. Build again (section 3), run the tests (section 4), and make the release (section 7).

Keys made with the mock key file then stop working, and you make the restaurant's key with the real key file.

## 7. Making the release for a restaurant

1. Build the program (section 3) and check the tests pass (section 4).
2. Open **PowerShell** in the project folder (in File Explorer, type `powershell` into the address bar), and type:

   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\package.ps1
   ```

3. The result is `dist\RestaurantManager-2.0.0.zip`. It holds the app and everything it needs, the
   restaurant's README, the licence notices, and the text and theme files (section 8). It never holds RMKeygen or
   any key file; the script checks.
4. The restaurant unzips it anywhere and starts `RestaurantManager.exe`. Nothing else is installed. On the first
   start it asks for a licence key for its machine code (section 6.2).

## 8. Changing texts and fonts

Every text the app shows is in one file, and the fonts are in another. You can change them without building
again.

- **Texts**: `resources\texts\en.json` in the repository, and `texts\en.json` next to `RestaurantManager.exe` in a
  release. Change a text after the colon, keeping the quotes and any `%1` or `%n` in it: these are where the app
  puts a name or a number. For example, `"new_bill": "&New bill"` can become `"new_bill": "&New ticket"`. The `&`
  marks the letter used with Alt.
- **Fonts**: `resources\theme.json` in the repository, and `theme.json` next to `RestaurantManager.exe` in a
  release. It sets the two font families (one for text, one for headings) and the three sizes (small, normal
  and large).

- **Colours**: also in `theme.json`, under `"colors"`, by name: `primary` is the main orange, `sidebar` the dark
  side bar, `danger` the red of errors, and so on. Write a colour as `#RRGGBB`. docs/UI-DESIGN.md, section 2,
  lists what each name is used for.

Restart the app to see the change. A file next to the program wins over the one built into it, so in a
release you only edit those two files; a text missing from it comes from the built-in one. If a file can't be
read, for example because a quote or comma is missing, the app uses the built-in one and writes the problem to
`restaurant.log` in its data folder.

## 9. When something goes wrong

| What you see | What to do |
| --- | --- |
| `qmake: command not found` or `mingw32-make: command not found` | The `export PATH=...` line of section 3 wasn't run in this window. Run it again. |
| `Project ERROR: ... Qt license file was not found` | Qt's `mkspecs\qconfig.pri` lacks a fix. Copy `C:\Qt` from the PC that works, or see CLAUDE.md, "Toolchain". |
| `Permission denied` or `Device or resource busy` while building or testing | Windows Defender is scanning a new program. Wait a minute and run the same command again. |
| The app starts but no window appears | `qt.conf` is missing next to the program. Build again; the build writes it. |
| The app asks for a licence key again | It is a different data folder, or the machine code changed. Paste the same key, or make a new one (section 6.2). |
| A test says `FAIL!` | Read the line under it in `result.txt`: it says what was expected and what happened. |
