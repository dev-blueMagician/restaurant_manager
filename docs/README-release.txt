Restaurant Manager 1.0
======================

Back-office software for one restaurant on one Windows PC: ingredients and stock, suppliers and purchasing,
recipes and costing, daily sales, payables and expenses, and reports. It works without the internet.

Requirements: Windows 10 or 11, 64-bit.


Installing
----------
1. Unzip this folder anywhere you like, for example to C:\Restaurant Manager.
2. Start RestaurantManager.exe. You may want to pin it to the taskbar.

Nothing is installed into Windows. To remove the program, delete the folder. Your data is kept separately (see
below) and stays until you delete it.


The first start
---------------
1. Activation. The program shows this PC's machine code. Send it to your supplier, who sends back a licence key.
   Paste the key in and press Activate. The key works on this PC only.
2. Set-up. Enter the restaurant's name, choose the home currency (the one your sales and accounts are in) and
   choose a username and password for the manager. There is no default password; keep yours safe.
   The home currency can't be changed once money has been recorded.
3. Then sign in with that username and password.

If you forget the password, press "Forgot password" on the sign-in screen and follow the steps: your supplier can
issue a one-time reset code.


Your data
---------
Everything is kept in one database file in your Windows profile:

    %APPDATA%\RestaurantManager\restaurant.db

Type %APPDATA%\RestaurantManager into the address bar of File Explorer to open the folder.

Backups
- A backup is made automatically on the first start each day, in %APPDATA%\RestaurantManager\backups. The last
  30 are kept.
- Settings > Backup > "Back up now to a folder" makes a backup anywhere, for example on a USB stick. Do this
  regularly and keep the stick away from the PC: the automatic backups don't help if the PC itself is lost.
- Settings > Backup > Restore puts a backup back. The file is checked thoroughly first, and the data as it was is
  kept in the backups folder. You need the manager's password. A backup can be restored on another PC that has
  its own licence.


Trying it out with demo data
----------------------------
To look around before entering your own data, use a separate, empty data folder:

1. Open a Command Prompt in the program's folder and type:
       set RESTAURANT_DATA_DIR=%USERPROFILE%\Restaurant Manager demo
       RestaurantManager.exe
2. Activate if asked, and complete the set-up with any name and password.
3. Go to Settings > Backup and press "Load demo data".

The demo has two months of suppliers, deliveries, sales, a stock count, payments and expenses. Started normally
(without RESTAURANT_DATA_DIR), the program uses your real data folder, which the demo never touches.


Licences
--------
Restaurant Manager uses Qt, SQLite, the MinGW runtime and Monocypher. See THIRD-PARTY-NOTICES.txt and the
licences folder.
