Restaurant Manager 2.0
======================

Back-office software for one restaurant on one Windows PC: bills in three currencies, customers who pay later,
rooms and tables, ingredients and stock, suppliers and purchasing, recipes and costing, payables and expenses,
and reports. Admins see everything; clerks enter bills and take customer payments. It works without the
internet.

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
2. Set-up. Enter the restaurant's name, and choose a username and password for the first admin. There is no
   default password; keep yours safe. There are always three currencies: 内货 (元, the one your accounts are
   in), 外货1 ($) and 外货2 (RMB), shown in blue, red and green.
3. Then, as the admin:
   - Settings > Currencies: change the names or symbols of the three currencies if you like, and enter the
     exchange rates of 外货1 and 外货2. Enter a new rate whenever it changes.
   - Settings > Rooms and tables: add your dining rooms and their tables.
   - Recipes & menu: add your dishes, with a price in each currency.
   - Settings > Users: add a clerk account for each person who enters bills.


Every day
---------
- Daily sales > Bills: enter each bill. Choose the room and table, type the first letters of a dish to find it,
  type the quantity and press Enter. Enter what was paid in either currency, or both. A bill that isn't fully
  paid needs a customer, who then owes the rest.
- Customers: take payments from customers who eat on account, and print their statements.
- The home screen shows what needs attention: low stock, supplier bills due, and customers who have owed for
  more than 30 days.

Press F1 at any time for the list of hotkeys. GLOSSARY.txt, in this folder, explains the words the program uses,
such as balance, credit and void, in plain language.


Forgotten passwords
-------------------
- A clerk asks an admin, who sets a new password in Settings > Users.
- An admin asks another admin. If there is none, press "Forgot password" on the sign-in screen and follow the
  steps: your supplier can issue a one-time reset code.


Upgrading from an earlier version
---------------------------------
Unzip the new version into its own folder and start it. The first time it opens your data, it copies the data as
it was to %APPDATA%\RestaurantManager\backups\restaurant-before-upgrade-<date>-schema<N>.db before changing
anything. To go back, start the earlier version and restore that file (Settings > Backup > Restore).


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
  kept in the backups folder. You need an admin's password. A backup can be restored on another PC that has its
  own licence.


Changing the wording and the fonts
----------------------------------
- texts\en.json holds every text the program shows. Change a text after its colon, keeping the quotes and any
  %1 or %n, which is where a name or number goes.
- theme.json holds the two fonts (text and headings), the three sizes (small, normal and large) and the
  colours, such as "primary" (the orange of the main buttons). Write a colour as #RRGGBB.

Restart the program to see the change. If a file can't be read, the program uses its own built-in texts or fonts
and notes the problem in restaurant.log in the data folder. Keep a copy of a file before changing it.


Trying it out with demo data
----------------------------
To look around before entering your own data, use a separate, empty data folder:

1. Open a Command Prompt in the program's folder and type:
       set RESTAURANT_DATA_DIR=%USERPROFILE%\Restaurant Manager demo
       RestaurantManager.exe
2. Activate if asked, and complete the set-up with any name and password.
3. Go to Settings > Backup and press "Load demo data".

The demo has two months of suppliers, deliveries, bills in three currencies, customers and their payments, rooms
and tables, a stock count, supplier payments and expenses. It also has a clerk: sign out, then sign in as
"clerk" with the password "noodles 2026" to see what a clerk sees. Started normally (without
RESTAURANT_DATA_DIR), the program uses your real data folder, which the demo never touches.


Licences
--------
Restaurant Manager uses Qt, SQLite, the MinGW runtime and Monocypher. See THIRD-PARTY-NOTICES.txt and the
licences folder.
