# Restaurant Manager: requirements and architecture

Status: **confirmed**, 2026-11-15.

## 1. Product

A Windows desktop **back-office app for one restaurant, used by its manager on one PC**. It covers ingredients and
stock, recipes and their costs, suppliers and purchasing, money owed and paid in several currencies, and statistics,
including a supplier ranking that shows who you buy the most from. It works offline and needs no server.

It is modelled on the back-office side of apps such as Toast (with xtraCHEF) and MarketMan:

- supplier invoices drive ingredient costs
- recipes are costed from those costs
- price rises are flagged
- stock counts are compared with what recipes say should have been used.

Unlike those apps it is not a till. Sales are typed in once a day.

**Technology:** C++ with Qt 5.12.12 (Widgets), and SQLite through Qt's built-in driver. Section 9 has the details.

**Who uses it:** one manager account. There are no staff accounts or roles. *(Version 2: admins and clerks,
section 15.2.)*

**Access:** the app runs only on a PC that has been unlocked with a licence key issued for that PC by the vendor's
key generator, and only after the manager signs in.

**Language:** English only (NFR-10).

**Scope of the first version:** everything in sections 2 to 10, including the items marked *(Should)*. Those are the
less essential ones, and are built last within each step if time is short. Section 11 lists what is left for later.

## 2. Licence and machine key

```
  Restaurant PC                                   Vendor (you)
  -------------                                   ------------
  App shows machine code  ---- copy & send ---->  RMKeygen.exe + private key file
                                                    signs the machine code
  App verifies the key    <--- licence key -----  (about 100 characters)
  with the public key
  built into the app
```

- **FR-L1** On every start, the app works out the **machine code** of the PC. It is a 20-character code, such as
  `7KD2M-Q9X4T-...`, derived from the Windows machine ID and the serial number of the system drive. It uses letters
  and digits that can't be confused (no I, L, O or U), and its last character is a check character, so the key
  generator rejects a mistyped code.
  - A key stays valid after RAM, network card, USB or Windows update changes.
  - It stops working, and a new key is needed, after Windows is reinstalled or the system disk is replaced or
    reformatted. The data is not affected.
- **FR-L2** Without a valid key the app shows only the **activation screen**. That screen has:
  - the machine code, with a Copy button
  - a box to paste the key, and a button to load a key from a file
  - an Activate button.
  Nothing else in the app is reachable from it.
- **FR-L3** A **licence key** is an Ed25519 digital signature over the machine code, made with the vendor's private
  key. The app holds only the matching public key, so the app can check keys but cannot make them. Keys are
  permanent.
  - A key is about 100 characters long. It is meant to be copied and pasted (by email or chat), not typed or read
    out over the phone.
  - A short typeable key would only be possible if the app contained a secret, and anyone who dug that secret out
    of the `.exe` could make unlimited keys.
- **FR-L4** The key is saved in the data folder and checked on every start. If the machine code changes (FR-L1),
  the app returns to the activation screen and shows the new code. The data is untouched.
- **FR-L5** The **key generator** (`RMKeygen.exe`) is a separate program for the vendor only. It is never shipped
  to restaurants. It can:
  - create the vendor key pair once. The private key file is protected by a passphrase and is never stored in the
    repository. (The mock key pair used during development is the one exception: it is kept in `RMKeygen/` in the
    repository, and is replaced by a real key pair before the app goes to any restaurant.)
  - issue a licence key from a machine code
  - issue a password reset code from a reset request (FR-A5)
  - keep a log of every key and code it issued (date, machine code, your note such as the restaurant's name) in a
    CSV file, `issued_keys.csv`, beside the private key file. The private key file lives in a folder you choose
    (by default `Documents\RMKeygen`), not in the build folder, so a clean rebuild can't delete it.
- **FR-L6** The public key is compiled into the app, from `src/core/licence/vendorpublickey.h`. The key generator
  shows the line to paste there when it creates the key pair. A build that still has the all-zero placeholder
  accepts no key at all. Making a new key pair means rebuilding the app, and every restaurant then needs a new key. **Losing the private key file means no new keys can be issued** for the current
  build, so keep a copy offline.

## 3. Manager account and security

- **FR-A1** **First run.** With no account yet, the app asks for the restaurant's name, the home currency and
  the manager's username and password, entered twice. There is no default password. A password has at least
  8 characters and isn't the same as the username. Since 2026-12-10 the currencies are fixed (section 15.3), so
  first run no longer asks for one.
- **FR-A2** **Sign in** with username and password. After 5 failed tries in a row, the app makes you wait
  30 seconds, and the wait doubles after each further failure, up to 15 minutes. The count survives restarting
  the app.
- **FR-A3** **Idle lock.** After a period without input (10 minutes by default, settable from 1 to 60) the window
  is covered by a lock screen that asks for the password. Work in an open form is kept underneath and is still
  there after unlocking. Ctrl+L locks at once.
- **FR-A4** **Change password** (the current password is required) and change username.
- **FR-A5** **Forgotten password.** The sign-in screen offers "Forgot password". The steps are:
  1. The app shows a 30-character **reset request code**: the machine code plus a random part.
  2. You send that code to the vendor, whose key generator signs it and returns a **reset code**.
  3. Entering the reset code lets the manager set a new password.
  A reset code works on this PC only, works only once, and stops working as soon as a new request is made.
  The vendor should confirm who is asking before issuing one.
- **FR-A6** **Audit log**. It records:
  - activation, sign-ins, failed sign-ins, locks, password changes and resets
  - price and recipe changes
  - posting and reversing receipts, returns, payments, expenses and sales
  - stock adjustments, restores and settings changes.
  It never records passwords, keys or codes. The manager can view and filter it (Settings > Audit log: by dates,
  by what was done, and by words in the details).

## 4. Currencies and money

- **FR-C1** The **home currency** is chosen at first run from a list of common currencies, or entered by hand as
  code, symbol and decimal places from 0 to 3. Its code and decimal places can be corrected until any money or
  exchange rate has been recorded, and are fixed after that. Its name and symbol can always be changed.
- **FR-C2** The manager adds **other currencies** (code, name, symbol, decimal places) and can deactivate them.

FR-C1 and FR-C2 were replaced on 2026-12-10 by three fixed currencies, of which only the names and symbols can
change (FR-M1). Rates (FR-C3) are now described by name: "1 外货1 = 32.45 内货".

- **FR-C3** **Exchange rates** are entered by hand, by date: "1 USD = 32.45 TWD on 2026-11-15". Rates have up to
  10 decimal places. The rate list keeps its history, and the app never fetches rates from the internet. There is
  one rate per currency per day: saving another for the same day replaces it. A rate entered by mistake can be
  deleted, because every entry keeps its own copy of the rate it used.
- **FR-C4** **Every money entry is in one currency** (a purchase, payment, return or expense), by default the
  supplier's. Its form shows the amount and the home equivalent, updated as you type. The rate is filled in from the latest rate on or before the entry's date, and can be overridden for that
  entry, for example with the rate your bank actually charged. The entry stores its amount, currency, rate and home
  amount. Editing rates later never changes amounts already recorded.
- **FR-C5** **Display.** Lists show the original amount and the home amount side by side, for example
  `USD 120.00 | NT$ 3,900`. Totals, stock values,
  costs and reports use the home currency. A report can be switched to another currency, converted at the latest
  rate, and is then labelled with that rate.
- **FR-C6** If there's no rate on or before the entry's date, the form asks for one and offers to save it to the
  rate list.

## 5. Ingredients and stock

**Units.** Each ingredient has one **base unit**: grams, millilitres or pieces. You can type kg or L wherever a
quantity is entered, and the app converts it. Quantities are kept to 0.001 of the base unit.

- **FR-I1** An **ingredient** has:
  - name (unique) and category: meat, seafood, vegetables and so on, from a list you can edit
  - base unit and display unit, for example stored in g and shown in kg
  - reorder level, and an optional reorder quantity
  - preferred supplier and storage location, such as fridge, freezer or dry store
  - notes and an active flag.
  An ingredient that has ever been used is deactivated, never deleted.
- **FR-I2** **Every stock change is a movement** in a ledger that can't be edited or deleted. On hand is the sum of
  the movements. Stock is valued at **weighted average cost** in the home currency: receipts add value at their
  cost, and stock going out removes value at the current average cost. Taking out everything on hand removes
  exactly the value left, so rounding never leaves stray value behind. Stock that goes below zero is valued at the
  last average cost.
  - A wrong opening stock, waste, staff meal or kitchen use entry is reversed by an exact opposite entry; both
    stay in the ledger. Opening stock that has already been partly used is corrected with a stock count instead.
- **FR-I3** **Incoming stock:**
  - purchase receipts (section 6)
  - opening stock (quantity and unit cost, used when setting up)
  - gains found by a stock count.
- **FR-I4** **Outgoing stock:**
  - sales consumption, worked out from recipes when daily sales are saved (section 7)
  - waste, with a reason (spoiled, expired, damaged, preparation error, other) and a note
  - staff meals
  - kitchen use not covered by recipes
  - returns to supplier
  - losses found by a stock count.
- **FR-I5** **Stock count.** A count is taken as at the end of a business day, for all ingredients or for one
  category or location.
  - You enter counted quantities. The app shows expected, counted and the difference, in quantity and in value.
  - A count can be saved as a draft. Posting it writes the differences as adjustments, and a zero difference
    writes nothing.
  - **Posting a count closes stock up to that day**: no stock movement can then be dated on or before it. Other
    counts for the same day, such as a second location, can still be posted; a count for an earlier day can't.
  - Ingredients left uncounted on a count are left as they are.
  - The count screen warns if sales for that day haven't been entered yet: when the count is started, on the
    count sheet, and when it is posted.
- **FR-I6** **Low stock.** Ingredients at or below their reorder level are listed, with a suggested quantity to
  order, and counted on the home screen. The suggestion is the reorder quantity, or enough to bring the stock to
  twice the reorder level if none is set. An ingredient with no reorder level is never low. *(Should)* A purchase
  order to the preferred supplier can be created straight from that list: one draft per supplier, rounded up to
  whole packs of one of its catalogue items.
- **FR-I7** **Sales consumption may take stock below zero.** That is flagged, never blocked. Waste, staff meals,
  kitchen use and returns can't take more than is on hand.
- **FR-I8** **Movement history** for each ingredient or for all of them, filtered by date and type, and exportable
  to CSV.

## 6. Suppliers and purchasing

- **FR-P1** A **supplier** has:
  - name (unique) and contact person
  - phone, email and address
  - tax or registration number
  - default currency and payment terms in days
  - an optional quality rating from 1 to 5 that you give
  - notes and an active flag.
- **FR-P2** The **supplier catalogue** lists what each supplier sells. Each item has:
  - the ingredient it supplies
  - the supplier's own code and name for it
  - a pack description and the pack size in the ingredient's unit, such as "Case 6 x 1 L" = 6000 ml
  - the last price per pack and its currency, updated from receipts. Before the first delivery, a quoted price can
    be entered by hand.
  One ingredient may come from several suppliers. A **price comparison** shows the cost per base unit in the home
  currency from each of them, at the exchange rate of each price's date.
- **FR-P3** *(Should)* A **purchase order** has:
  - supplier, order date and expected delivery date
  - lines of catalogue items, with number of packs and expected price
  - a note.
  Its status goes draft, then sent, then partly received, then received, or it is cancelled. It can be printed or
  saved as a PDF to send to the supplier.
  - Packs may be fractional, such as 2.5 cases. Only a draft can be changed or deleted, and goods can be received
    only against a sent order.
  - A cancelled order is final. A received order opens again if one of its deliveries is reversed.
- **FR-P4** A **goods receipt** records a delivery against a purchase order, in which case its outstanding lines are
  filled in, or a direct purchase with no order. It has:
  - date, supplier invoice number and invoice date
  - currency and rate
  - lines with packs received and price per pack
  - an optional discount and, *(Should)*, extra charges such as delivery, which are spread over the lines by value
    so they become part of the cost.
  Posting a receipt, in one step:
  - adds the stock
  - records the amount owed to the supplier
  - updates the catalogue's last price
  - updates the purchase order's received quantities.
  The discount, like the charges, is spread over the lines by value. The home-currency total is split over the
  lines so that they add up to it exactly. The amount owed is due on the invoice date plus the supplier's payment
  terms.
- **FR-P5** **Price change alert.** When a received price per base unit differs from that supplier's previous price
  by more than a threshold (5% by default), the line is highlighted. The change is listed on the home screen and in
  the price change report. The comparison is with the same supplier's latest earlier delivery of the same
  ingredient. It uses the price before discount and charges, in the invoice currency when both are in the same one,
  and in the home currency otherwise.
- **FR-P6** **Return to supplier**: the item, quantity, reason and the receipt it came from. It takes stock out, and
  reduces what you owe by a credit in that receipt's currency. The credit defaults to quantity times the price paid,
  after the line's share of discount and charges. The stock goes out at the average cost (FR-I2). A return can be
  reversed.
- **FR-P7** **Posted receipts are not edited.** A mistake is corrected by reversing the receipt, which keeps it on
  record, and entering it again. A receipt can't be reversed once a payment has been allocated to it, or if its date
  is closed by a stock count.
  - A reversal needs a reason.
  - It is refused while returns against the receipt stand; those are reversed first.
  - It is also refused once some of the receipt's stock has been used. The corrected receipt is entered first, then
    the wrong one is reversed.
  - The catalogue's last price goes back to the latest delivery that still stands.

## 7. Recipes, menu and daily sales

- **FR-R1** **Menu**: categories and dishes. A dish has a name, category, selling price in the home currency,
  recipe and active flag.
- **FR-R2** A **recipe** is the standard quantity of each ingredient used for one portion of the dish. Each line
  has an ingredient, a quantity in any compatible unit and a **yield %** (100% by default). The stock used is the
  quantity divided by the yield, so 200 g of fish at 80% yield uses 250 g.
- **FR-R3** *(Should)* **Prep recipes** are batch items such as sauces and stocks. Example: "Tomato sauce, batch
  makes 2 L", with its own ingredient lines. Dishes can use them by quantity: "100 ml tomato sauce". Prep items
  are not kept as stock. When sales are saved, each one is broken down into its raw ingredients. A recipe that uses
  itself, directly or through others, is refused.
- **FR-R4** **Costing.** The cost per portion is worked out from current average costs. An ingredient with no stock
  history uses its latest catalogue price, and one with neither is flagged "no cost". The recipe screen shows the
  cost, the food cost % (cost ÷ price) and the gross margin as you edit. The dish list highlights dishes above a
  target food cost % (30% by default).
  - An ingredient "has stock history" once it has a cost basis (a delivery, opening stock or count gain). Its
    cost is then the average cost, even while none is on hand. The catalogue price used otherwise is the most
    recent one from any supplier, converted at its own date's rate.
  - A component is on a recipe once; a prep recipe's measure (weight, volume or pieces) is fixed while other
    recipes use it. A prep recipe that is used can't be deleted, but it can be deactivated.
- **FR-R5** A dish without a recipe can still have sales. It deducts no stock and is marked "no recipe".
- *(Version 2: bills replace the daily sales sheet as the way sales are entered; see section 15.4. FR-S2 to FR-S4
  still describe how the day's sales drive stock.)*
- **FR-S1** **Daily sales sheet.** You pick a business date and get a grid of active dishes, grouped by category.
  - Sales are in the home currency, at the prices actually charged. Tax is not recorded separately.
  - For each dish you enter the quantity sold. The unit price is filled in from the menu and can be changed for that
    day, for example for a promotion.
  - The sheet shows each line's revenue and the day's total.
  - An "other revenue" amount with a note covers takings that aren't by dish.
  - Quantities are whole portions; an empty quantity is none. A dish that has been deactivated still shows on a day
    it was sold.
- **FR-S2** **Saving a day** records its sales and, in the same step, the stock used according to the recipes.
  Each line keeps its food cost as worked out when it was saved. Stock that goes below zero is named in a warning
  (FR-I7).
- **FR-S3** **Editing a saved day** is allowed until a stock count closes that date. For each changed line, its old
  stock movements are reversed exactly and new ones are written using the **current** recipe. A line whose price
  alone changed keeps its stock movements. Leaving a day with unsaved changes asks first.
- **FR-S4** A calendar shows which days have sales entered, so gaps are easy to spot. A gap is a day with nothing
  saved, from the first day with sales up to yesterday; a day saved with no sales (the restaurant was closed)
  isn't a gap.

## 8. Finance

- **FR-F1** **Payables.** Each posted receipt is an amount owed in its own currency, and is due on the invoice date
  plus the supplier's payment terms. Supplier balances are kept per currency. The home screen lists what is overdue
  or due within 7 days.
  - What is still owed on a receipt is its total, less the credit of its returns that stand, less what payments
    that stand have paid on it. A supplier's balance is what is still owed less the credit it holds.
- **FR-F2** **Payments to suppliers** record:
  - supplier and date
  - currency, amount and rate
  - method (cash, bank transfer, card, cheque or other)
  - reference and note.
  A payment is allocated to open receipts in the same currency, oldest first by default, or chosen by hand. Any
  unallocated remainder is a credit with that supplier, used against later receipts.
  - "Oldest first" is by due date. Credit is used, oldest payment first, as soon as the next receipt from that
    supplier in that currency is posted; it can also be used by hand against an open receipt.
  - A return against a receipt that was already paid turns what it credits into credit with the supplier.
  - What a payment paid is kept as insert-only rows; moving money back off a receipt is a negative row.
  - Payments and expenses can't be dated in the future.
- **FR-F3** *(Should)* **Exchange difference.** A foreign-currency receipt and its payment can have different home
  values. That difference is reported as an exchange gain or loss. For each part of a receipt that a payment pays,
  it is that part at the receipt's rate less that part at the payment's rate, and it falls on the day the part was
  paid.
- **FR-F4** **Other expenses** record date, category (rent, utilities, wages, maintenance, marketing, other, and you
  can edit the list), description, amount, currency, rate, method, and an optional supplier.
- **FR-F5** **Supplier statement**: for a date range, it lists one supplier's receipts, returns and payments, with a
  running balance for each currency. It can be printed, saved as PDF or exported to CSV. Receipts are dated by
  their invoice date. The opening balance is everything before the start of the period.
- **FR-F6** Payments and expenses are **voided with a reason**, never deleted. Voided entries stay visible and are
  left out of totals. Voiding a payment makes what it paid owed again. Reversed receipts and returns are shown
  the same way on a statement.

## 9. Statistics and reports

Every report takes a period: today, this week, this month, last month, this year or custom dates. Trends can be
grouped by day, week or month. Every report exports to CSV and, *(Should)*, prints or saves as PDF.

- Weeks start on Monday. "The previous period" is the previous month(s) for a period of whole months, and
  otherwise the same number of days just before. On the home screen, this week and this month so far are compared
  with the same days of the week or month before.
- Reports that describe now (stock on hand, low stock, price comparison) don't take a period.
- Food cost from recipes is what each sales line cost when it was saved. Charts are drawn with QPainter.

**Home screen (dashboard):**
- revenue for today, this week and this month, each against the previous period
- food cost % this month
- low-stock list
- payables overdue or due soon
- recent price rises
- days with no sales entered
- draft counts and open purchase orders.

**Performance:**
- **RP-1 Sales summary.** Revenue over time with a chart, portions sold, average per day, and comparison with the
  previous period.
- **RP-2 Dish performance.** For each dish: portions sold, revenue and share of revenue, cost per portion, total
  cost, gross profit and food cost %. *(Should)* A **menu engineering** class places each dish by popularity and
  margin:
  - Star: popular, high margin
  - Plowhorse: popular, low margin
  - Puzzle: unpopular, high margin
  - Dog: unpopular, low margin

  A dish is popular when it sells at least 70% of an equal share of the portions sold, and has a high margin when
  its gross profit per portion is at least the average over all portions.
- **RP-3 Category performance**: the same figures for each menu category.
- **RP-4 Profit summary.** Revenue, minus food cost, minus waste, minus other expenses, gives the operating result.
  Food cost is shown in two ways:
  - **theoretical**: worked out from recipes
  - **actual**: opening stock + purchases − closing stock, shown when the period starts and ends with a posted count.

  "A posted count" means a count of all ingredients posted for the day before the period and one for its last day.
  Purchases are deliveries and opening stock less returns, at cost. Staff meals, kitchen use and exchange gains or
  losses are listed under the result, not in it, and the actual food cost is set against the food cost from recipes
  plus recorded waste, staff meals and kitchen use.

**Materials:**
- **RM-1 Stock on hand and value** by category or location, and the low-stock list.
- **RM-2 Usage** of each ingredient: by sales, waste, staff meals, kitchen use and count adjustments, in quantity and
  value.
- **RM-3 Theoretical vs actual usage** between two posted counts:
  - actual usage = opening + received − closing
  - theoretical usage = what recipes say the sales used.
  The variance is shown in quantity, value and %. A large variance points to over-portioning, waste that wasn't
  recorded, or theft.

  The variance is actual usage less what sales and recorded waste, staff meals and kitchen use explain, valued
  as the counts valued it; its % is of what sales used. The two counts are those posted for the day before the
  period and for its last day; without them the ledger's figures are used, and the report says so.
- **RM-4 Waste** by reason and by ingredient.
- **RM-5 Purchase prices.** The price history for each ingredient and supplier, with a chart, and a list of price
  changes.
- **RM-6 Movement history.**

**Suppliers:**
- **RS-1 Supplier ranking** for the period. For each supplier it shows:
  - purchases in the home currency, net of returns, and the share of total spend
  - number of deliveries and number of distinct items
  - average delivery value
  - returns as a %
  - number of price rises
  - *(Should)* on-time delivery %, judged against the purchase order's expected date
  - your quality rating
  - amount owed.
- **RS-2 Supplier tiers.** You define tiers by share of spend over the last 12 months, for example Gold at 30% or
  more, Silver at 15% or more and Bronze at 5% or more. Each supplier's tier is shown in the supplier list and in
  the ranking. These are the suppliers you buy most from, and so the ones to consider for a premium or credit.
  The tiers are edited in Settings > Supplier tiers; Gold 30%, Silver 15% and Bronze 5% are set to begin with.
  On-time delivery counts deliveries against an order with an expected date that arrived on or before it.
- **RS-3 Spend trend**: monthly spend for each supplier, and spend by supplier and ingredient category.
- **RS-4 Supplier statement** (FR-F5).
- **RS-5 Price comparison** (FR-P2).

## 10. Settings, backup and data

- **Settings:**
  - restaurant name and address, which appear on purchase orders
  - currencies and rates
  - idle lock minutes
  - target food cost %
  - price alert threshold
  - supplier tiers
  - the editable lists: ingredient categories, locations, expense categories, waste reasons.
- **Backup.** A dated backup is made automatically on the first start each day, and the last 30 are kept. The
  manager can also back up to any folder, such as a USB stick.
- **Restore** needs the password. The chosen file is checked thoroughly first: its schema, integrity, foreign keys
  and ledger totals. If any check fails, nothing changes. A backup can be restored on another licensed PC, because
  the data isn't tied to the licence.
  - Backups are whole copies of the database made with SQLite's `VACUUM INTO`, so they are consistent while the
    app is in use. Automatic ones are `backups\restaurant-YYYY-MM-DD.db`. A failed automatic backup is logged and
    doesn't stop the app.
  - The checks are:
    - the file is a Restaurant Manager database of this version or older
    - `PRAGMA integrity_check` and `PRAGMA foreign_key_check` pass
    - stock levels equal the stock ledger, deliveries equal their lines, and no payment pays more than its amount
    - there is a manager account.
  - The password asked for is the signed-in manager's, and wrong tries count toward the sign-in wait (FR-A2).
  - The checked backup is staged in the data folder. The app then starts again and puts it in place before
    opening the database, checking it once more. The data as it was is kept as
    `backups\restaurant-before-restore-<date-time>.db`. An older backup is brought up to date by the usual
    migrations. After a restore, sign in with the account that was in the backup.
- **Demo data.** Settings > Backup can fill a new, empty database with two months of example data, for trying
  the app in a separate data folder.
- **Nothing that has been used is deleted.** Records are deactivated, voided or reversed. Only drafts can be deleted.

## 11. Not in the first version

- taking orders at a till, a kitchen display, online ordering (version 2 adds bills with rooms and tables, entered
  after the fact or as they happen, section 15.4)
- payroll and scheduling (version 2 adds admin and clerk accounts, section 15.2)
- more than one restaurant or PC, network or cloud sync
- importing sales from a POS or CSV file
- scanning invoices, barcodes
- allergens and nutrition
- automatic exchange rates
- tax returns
- encrypting the database
- an installer (the first version ships as a zip folder).

Any of these can be added later.

## 12. Non-functional requirements

- **NFR-1** Windows 10 or 11, 64-bit. The app contains no network code at all.
- **NFR-2** Only one copy runs at a time. A second start is refused with a clear message.
- **NFR-3** **Exact numbers, never floating point.**
  - Money is whole minor units, such as cents.
  - Quantities are whole thousandths of a base unit.
  - Rates are whole units of 10⁻¹⁰.
  Every conversion rounds half up, in one shared function. Negative halves round away from zero (−2.5 becomes −3),
  so reversing an entry gives exactly the negative of its conversion.
- **NFR-4** **Integrity in the database itself.** That means foreign keys, checks and triggers: the stock ledger
  can't be edited, and the on-hand figure always equals the ledger. Every multi-step change is one transaction.
- **NFR-5** **Passwords** are hashed with Argon2id, using a random salt. Random numbers come from Windows'
  `BCryptGenRandom`.
- **NFR-6** **Plain text.** Text you type is always shown as plain text. Qt's labels otherwise guess, and would treat
  text that looks like HTML as formatting.
- **NFR-7** **Screens** work at 1366 x 768 and above, can be used fully from the keyboard, and remember their size.
- **NFR-8** Reports over 3 years of data open within 2 seconds.
- **NFR-9** **Tests.** Business rules, money arithmetic, the licence and the database rules are tested without the
  interface. Every screen is opened in an automated test.
- **NFR-10** The interface is in English only. Its text still goes through Qt's translation system, so a translation
  could be added later without changing code, but none is made for the first version. *(Version 2: texts come
  from a JSON text file instead, FR-T1.)*

## 13. Architecture

### Build and libraries

| | |
|---|---|
| Qt | 5.12.12, the last long-term-support release below 5.14, with MinGW 7.3 64-bit. Built with `qmake`. |
| C++ | C++11. The code avoids Qt APIs newer than 5.6 where that costs nothing. Qt no longer offers 5.6 for download, so a 5.6 build isn't tested. |
| Qt modules | Core, Gui, Widgets, Sql (SQLite), PrintSupport, Test. All are LGPLv3 and dynamically linked, so the app can be sold. **Qt Charts is not used**, because it is GPL-only. Charts are drawn with `QPainter`. |
| Crypto | [Monocypher](https://monocypher.org) 4, a small C library under CC0 or BSD-2-Clause, copied into the repository. It provides Ed25519 keys, Argon2id passwords and the key generator's encrypted private key file. No OpenSSL. |

### Layers

```
  Screens and dialogs (Qt Widgets)   src/app        what the manager sees; no SQL, no business rules
        |
        v
  Services (plain C++)               src/core       every rule, check, conversion and audit entry;
        |                                           one transaction per change
        v
  Database access                    src/core/db    connection, migrations, transactions
        |
        v
  SQLite file                        restaurant.db  constraints and triggers as the last defence

  Licence and crypto                 src/core/licence   machine code, key checking, password hashing
  Key generator                      keygen/            vendor-only program; shares the licence code
```

`src/core` is a static library with no Widgets dependency, so tests and the key generator use it without any
screens. `src/app` is a second static library holding the screens, so the screen tests can open every one of them;
`src/main` only holds `main()` for `RestaurantManager.exe`.

### Repository layout

```
restaurant_manager/
  restaurant_manager.pro      top-level qmake project: core, app, main, keygen, tests
  3rdparty/monocypher/
  src/core/                   money, units, database, services, licence
  src/app/                    screens and dialogs
  src/main/                   RestaurantManager.exe
  keygen/                     RMKeygen.exe (never shipped to restaurants)
  tests/
  docs/
```

### Data model

```
  currencies --< exchange_rates

  suppliers --< supplier_items >-- ingredients --< stock_movements
      |                                |               (insert-only; each row says which receipt,
      +--< purchase_orders --< lines   |                return, sales day, count or waste caused it)
      +--< receipts --< receipt_lines  +--< recipe_lines >-- dishes >-- menu_categories
      +--< supplier_returns            |        |
      +--< payments --< allocations    |        +-- prep_recipes (lines point to ingredients
      +--< expenses                    |                          or other prep recipes)
                                       +--< stock_count_lines >-- stock_counts
  sales_days --< sales_lines >-- dishes

  manager (one row)   audit_log   settings   supplier_tiers   lists (categories, locations, reasons)
```

- **Money rows carry their own currency, rate and home amount.** That is why changing a rate never changes the past.
- **The ledger is the truth.** `stock_movements` is insert-only, enforced by triggers. Each ingredient's on-hand
  quantity and stock value are kept equal to its movements by another trigger.
- **Snapshots.** A sales line stores the dish name and the price charged. Its stock movements store exactly what was
  taken. Later menu or recipe changes don't alter the past.
- **Dates.** Business dates are stored as local calendar dates (`YYYY-MM-DD`), and the time each row was created as
  UTC.

### Key flows

- **Start.** Take the single-copy lock, then open the database and apply any new migrations. Next comes the licence
  check (otherwise the activation screen), then first run setup (only when there is no account yet), then sign in,
  and finally the main window.
- **Posting a receipt.** In one transaction:
  1. Read the supplier, catalogue items and rate.
  2. Convert each line to the home currency.
  3. Write the receipt, its lines and one stock movement per line, then check for price changes.
  4. Update the catalogue prices and the purchase order.
  5. Write the audit entry.
  Any failure undoes all of it, and the form stays filled in.
- **Saving a sales day.** In one transaction:
  1. Expand each dish's recipe, and any prep recipes, into raw ingredients.
  2. Write the sales lines and the consumption movements.
  3. For lines that changed, first write exact reversals of their previous movements.
- **Licence check.** Compute the machine code, read the saved key and verify the signature with the built-in public
  key. Nothing is sent anywhere.

### Main window

A left-hand navigation, as in Toast's back office:

- Home
- Daily sales
- Ingredients & stock
- Recipes & menu
- Suppliers
- Purchasing
- Finance
- Reports
- Settings

Most screens are a filterable table with a detail form. Lock is in the corner, with Ctrl+L as its shortcut.

### Files on disk

The data folder is `%APPDATA%\RestaurantManager`, unless the `RESTAURANT_DATA_DIR` environment variable points
elsewhere. It holds:

- `restaurant.db`
- `licence.key`
- `backups\`
- `restaurant.log`
- the single-copy lock file.

While a restore is waiting for the app to start again, the folder also holds `restore-pending.db` and
`restore-pending.txt`.

The release is a zip of the folder `windeployqt` produces, plus the Qt licence notice. `RMKeygen.exe`, its private
key file and its log stay with the vendor. `tools\package.ps1` makes it as `dist\RestaurantManager-<version>.zip`,
with a README for restaurants, the third-party notices and the licence texts.

## 14. Build order

Each step ends with its tests passing and a commit.

1. **Foundation.** Project skeleton, money, units and rates, database and migrations, Monocypher, licence and key
   generator, first run, sign in, idle lock and audit log.
2. **Stock.** Currencies and rates, ingredients, the stock ledger, waste and other outgoing stock, stock counts.
3. **Suppliers.** Suppliers, catalogue, receipts, returns and purchase orders.
4. **Recipes and sales.** Menu, recipes, prep recipes, costing and the daily sales sheet.
5. **Finance.** Payables, payments, expenses and supplier statements.
6. **Reports.** Reports, dashboard, charts, CSV and PDF.
7. **Finishing.** Backup and restore, audit view, packaging, README and demo data.

Version 2 (section 15), in this order:

8. **Texts and fonts.** The text file and the theme file (FR-T1, FR-T2). Every existing text moves to the file.
9. **Easier input.** Searchable choice lists, Ctrl and +/−, the hotkeys and their guide (FR-X1 to FR-X3).
10. **Users and roles.** Admins and clerks, sign out, and what each may see (section 15.2).
11. **Two currencies.** The second currency, dish prices in both, and every amount shown in both (section 15.3).
12. **Bills and customers.** Rooms and tables, customers, bills that drive the day's sales and stock, customer
    payments and statements (sections 15.4 to 15.6).
13. **Statistics.** RP-5, RP-6, RC-1 and RC-2, and the home screen (section 15.7).
14. **Documentation and demo data.** The glossary and setup guide, demo data with bills, customers, rooms and two
    currencies, and the release.

Asked for on 2026-12-10, after version 2:

15. **Three currencies.** 内货, 外货1 and 外货2 in blue, red and green; Settings > Currencies with names and symbols
    only; prices, bills, payments and balances in all three; every report in any one of them (section 15.3).

## 15. Version 2 (requested 2026-12-01)

These additions were asked for after version 1 was built. Where they change an earlier requirement, that
requirement says so. The words used here are explained in [GLOSSARY.md](GLOSSARY.md).

Decisions confirmed by the user on 2026-12-01:

- Dish prices are set in **both** currencies, separately. Since 2026-12-10 there are three currencies (section 15.3).
- **Bills replace the daily sales sheet.** The day's sales are added up from its bills.
- A **room** is a dining room or area of the restaurant, and each table belongs to one room.
- A **clerk** may enter bills and take customer payments, and nothing else.

### 15.1 Texts and appearance

- **FR-T1** **Every text the app shows comes from a text file**, not from the program code. The code refers to each
  text by a key, such as `bills.save`. The English texts are in `texts/en.json`.
  - The file is built into the program. A file with the same name in a `texts` folder beside the program takes its
    place, so wording can be corrected, or a translation made, without rebuilding.
  - A missing text falls back to the built-in English, and then to its key.
  - Texts that depend on a number have a form for one and a form for more ("1 dish", "3 dishes").
  - Only English is made now. The `RESTAURANT_LANGUAGE` environment variable picks another file
    (`texts/<language>.json`); without it, English is used. The texts are needed before the database is opened,
    so this isn't a setting inside the app.
  - Not in the text file:
    - what users type, such as dish names
    - audit log details, which are stored records
    - the database's own rule messages, a safety net that users don't normally see.
- **FR-T2** **Fonts and colours are set in one place**, `theme.json`, built in and overridable in the same way as
  the texts.
  - There are two font styles: **text** for everything ordinary, and **heading** for titles and key figures.
  - There are three sizes: **small** for hints and notes, **normal** for most things, and **large** for page
    headings.
  - Each screen element uses one combination, as listed in [UI-DESIGN.md](UI-DESIGN.md), so changing the file
    changes every screen.
  - The colours are named, such as `primary` or `danger`. A style sheet built into the program (`style.qss`) gives
    each kind of widget its look from those names, so changing a colour in the file changes it everywhere.
- This replaces NFR-10's use of Qt's translation system.

### 15.2 Users and roles

This replaces "one manager account" (section 1, section 3) and moves "staff accounts, roles" out of section 11.

- **FR-U1** **User accounts** have:
  - a username, unique ignoring case
  - a role: **Admin** or **Clerk**
  - a password, with the rules of FR-A1
  - an active flag.

  There is always at least one active admin. First run creates the first admin (FR-A1). After the upgrade, the
  version 1 manager account becomes an admin.
- **FR-U2** **Admins manage users** in Settings > Users: add a user, change their role, set a new password for
  them, and deactivate them. Anyone can change their own password and username (FR-A4).
- **FR-U3** **Signing in** is per user, and the wait after failed tries (FR-A2) is counted per user. The lock
  screen asks for the password of whoever is signed in. **Sign out** returns to the sign-in screen, so another
  user can sign in on the same PC.
- **FR-U4** **What each role can do:**
  - An **admin** can do everything.
  - A **clerk** can, by default:
    - enter and change bills (section 15.4) on the current business day
    - add customers, and take customer payments (section 15.5)
    - change their own password.

    By default a clerk never sees the home dashboard figures, the day summary, reports, finance, costs, stock,
    suppliers, purchasing or recipes.
  - **An admin chooses what clerks can use** (asked for 2026-12-10), in Settings > Users > What clerks can use,
    since that differs from one restaurant to another. It lists every page but Settings, which is for admins only,
    and four permissions: see the day summary, change the prices on a bill, enter and change bills of earlier days,
    and void customer payments and deactivate customers. At least one page stays ticked. Clerks see a change when
    they next sign in.
- **FR-U5** **The audit log** (FR-A6) records which user did each thing.
- **FR-U6** **A forgotten password:**
  - A clerk asks an admin to set a new one.
  - An admin asks another admin. If there is none, the reset code process of FR-A5 is used.

### 15.3 Three currencies (changed 2026-12-10)

This extends section 4. Version 2 had a main currency and an optional second one. On 2026-12-10 the user asked
for three fixed currencies instead, each with its own colour.

- **FR-M1** **There are always three currencies**, in this order:

  | Place | Name | Symbol | Colour | Made from |
  | --- | --- | --- | --- | --- |
  | A | 内货 (home goods) | 元 | blue | the home currency: New Taiwan dollars on a new install |
  | B | 外货1 (foreign 1) | $ | red | US dollars |
  | C | 外货2 (foreign 2) | RMB | green | Chinese yuan |

  - The accounts are kept in A: stock value, costs, supplier balances, expenses and profit.
  - Settings > Currencies shows only the name and symbol of each, which can be changed. Codes and decimal places
    aren't shown; B and C have two decimals.
  - First run no longer asks for a currency: A is New Taiwan dollars, in whole units (a mock choice; the user
    asked for mock settings).
  - Opening older data keeps its home currency as A, and a second currency chosen in version 2 as B. The names and
    symbols become those above.
  - B and C each have a list of rates (FR-C3), one rate a day, entered in Settings > Currencies.
- **FR-M2** **Dish prices** (and the prices of extra charges on bills) are set in all three currencies, separately:
  for example 180元, $ 5.50 and RMB 40.50.
- **FR-M3** **Customers pay in any of the three currencies, or several.** Every payment has three boxes, one for each.
  - What is paid in B or C counts at the bill's own price ratio: its B or C total divided by its A total. So paying
    the whole bill in any one currency settles it exactly, and no daily rate is needed.
  - A bill counts as fully paid when what is left is less than one minor unit in any of its currencies.
- **FR-M4** **Every amount of money is shown in all three currencies**, each in its colour.
  - Amounts that exist in all three have their own figures: prices, bills, customer balances, revenue and money
    received.
  - Amounts kept only in A (costs, stock value, supplier amounts, expenses, profit) are shown in B and C at the rate
    of their own date. "Now" figures use today's rate. The rate used is always the latest one on or before that
    day. With no rate, the currency shows "no rate".
  - An amount shows as "180元 | $ 5.50 | RMB 40.50": A, B, then C, each with its symbol. A symbol in Chinese, such
    as 元, follows the amount.
  - The home screen asks for today's rate of any foreign currency that has none.
- **FR-M5** **Reports are shown in one currency at a time** (section 15.7).

### 15.4 Bills

These replace the daily sales sheet (FR-S1 to FR-S3) as the way sales are entered. The user called them
"vouchers"; in a restaurant a voucher usually means a gift coupon, so the app calls them **bills**.

- **FR-B1** **A bill** records what one table or customer ordered and paid:
  - the business date, and the bill's **number**, which starts at 1 each day and is never reused
  - the **room** and **table** (section 15.6), both optional, for example for a takeaway
  - the **customer**, optional, chosen from Customers or typed in new with a name and phone number
  - the **lines**, each with:
    - a dish and its **quantity**
    - its price in A, B and C, from the menu. Admins can change the prices on a bill; clerks can't.
  - optional **extra charge** lines, such as a room fee, with a description and prices in A, B and C
  - the **total** in A, B and C, which is what the customer is charged
  - **paid now** in A, B and C
  - **still owed** in A, B and C (FR-M3), which is the total less what was paid
  - an optional note.
- **FR-B2** **Saving a bill updates the day's sales and stock.** The day's quantity of each dish is the sum of its
  bills, and the stock the recipes use follows:
  - When a dish's quantity for the day goes up, only the new portions take their stock out, with the current
    recipe (FR-S2). Earlier portions stay as they were taken out.
  - When it goes down, because a bill was changed or cancelled, the day's movements for that dish are reversed
    exactly and taken out again for the new quantity (FR-S3).

  Days closed by a stock count can't change.
- **FR-B3** **Changing and cancelling bills:**
  - Clerks can change a bill until the end of its business day. Admins can change it until a stock count closes
    the date.
  - Cancelling needs a reason. A cancelled bill stays visible, marked cancelled, and is left out of sales and
    balances.
- **FR-B4** **A bill that isn't fully paid must name a customer**, who then owes the rest (section 15.5).
- **FR-B5** **The Daily sales page** has two tabs:
  - **Bills**, for everyone: the day's bills, and the bill being entered.
  - **Day summary**, for admins: the calendar of FR-S4, and the day's totals per dish built from the bills,
    read-only.

  Days entered on the version 1 daily sheet keep their figures; they can be looked at but can't have bills.
- **FR-B6** **"Other revenue"** (FR-S1) is entered as an extra charge on a bill from now on.

### 15.5 Customer accounts

These are what a customer owes the restaurant, often called "credit" or "accounts receivable". They work like
supplier balances (section 8), the other way round.

- **FR-K1** **Customers** have a name, a phone number, other contact details, a note and an active flag. They can
  be added from a bill as it is entered.
- **FR-K2** **A customer's balance** is what their bills still owe, less any payment not yet used. It is shown in
  all three currencies.
- **FR-K3** **A customer payment** records:
  - the date, and the amounts in A, B and C (any of them)
  - the method, such as cash, card or transfer
  - a note.

  How it is used:
  - It pays the customer's oldest unpaid bills first, or the ones chosen.
  - Each bill takes the B and C parts at its own price ratios (FR-M3).
  - Anything left over is kept as credit in its own currency, and used on the customer's next bills.
  - Payments are voided with a reason, never deleted (FR-F6).
- **FR-K4** **A customer statement** lists one customer's bills and payments for a period, with a running balance
  in the currency chosen. It can be printed, saved as PDF or exported to CSV.

### 15.6 Rooms and tables

- **FR-R6** **Settings > Rooms and tables** lists the rooms, such as Main hall or Room 8, each with its tables,
  such as 1 to 12 or A1.
  - Rooms and tables have a name, a display order and an active flag. A table can also have a number of seats.
  - A room or table that has been used on a bill can only be deactivated.

### 15.7 Statistics

These are added to section 9.

- **Every report has three buttons, 内货, 外货1 and 外货2**, in the currencies' colours (changed 2026-12-10). The
  chosen one shows every amount of the report in that currency, and so do its chart, CSV, PDF and printout.
  - An amount kept in that currency is shown as it is, such as what a bill charged in 外货1.
  - Any other amount is converted at the rate on the last day of the period (or today, for "now" reports). Money
    received in several currencies is converted and added up.
  - Choosing a currency never leaves anything out: every customer and every bill is counted, whatever currency
    they paid in.
  - A note under the report says which rate was used, or that there is none.

- **RP-5 Sales by room.** For each day of the period and each room: the number of bills, and revenue, with totals
  and a chart.
- **RP-6 Money received.** For each day: what was paid on bills and by customer payments.
- **RC-1 Customer balances.** For each customer:
  - what was charged and paid in the period
  - their balance
  - the date and age of their oldest unpaid bill.
- **RC-2 Customer statement** (FR-K4).
- The home screen adds customer balances that are overdue for more than 30 days.

### 15.8 Easier input

- **FR-X1** **Every choice list can be searched by typing.** The items that contain what has been typed, anywhere
  in the name and ignoring capitals, are listed at once; Enter picks the highlighted one. This applies to every
  list: dishes, ingredients, suppliers, customers, rooms, tables, categories and the rest. Where a new item can be
  made, such as a customer on a bill, the list offers to make it.
- **FR-X2** **Ctrl and + adds 1, and Ctrl and − takes 1 away**, in any quantity or amount box and in table cells
  that hold one. A quantity never goes below 0.
- **FR-X3** **Hotkeys.** F1 shows every hotkey. The others:

  | Key | What it does |
  | --- | --- |
  | Ctrl+1 to Ctrl+9, Ctrl+0 | Go to a page (Ctrl+0 is the tenth, Settings) |
  | Ctrl+N | Start something new, such as a new bill |
  | Ctrl+S | Save |
  | Ctrl+Enter | Save the bill and start the next one |
  | Ctrl+F | Go to the page's search box |
  | F5 | Show the latest figures |
  | Ctrl+P | Print |
  | Ctrl+L | Lock the screen |

  Buttons show their hotkey in their tooltip.
- **FR-X4** **The screens follow [UI-DESIGN.md](UI-DESIGN.md).**

### 15.9 Documentation

- **[GLOSSARY.md](GLOSSARY.md)** explains, in plain words, every business and accounting term the app uses.
- **[SETUP.md](SETUP.md)** explains, step by step and without assuming experience:
  - preparing a PC for development
  - building and testing
  - running the app
  - using the key generator.
