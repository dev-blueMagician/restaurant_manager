# Restaurant Manager: screen design

How the screens look and behave from version 2 on (FR-X4). The requirements are in
[REQUIREMENTS.md](REQUIREMENTS.md) and the terms in [GLOSSARY.md](GLOSSARY.md).

## 1. Principles

- **Fast entry first.** The most frequent jobs are entering a bill and taking a payment. They are reached in one
  click or one key, they never need the mouse, and they keep the cursor where the next thing goes.
- **Type to find.** No one scrolls through a long list. Every choice list filters as you type (section 5).
- **One look everywhere.**
  - All texts come from `texts/en.json` and all fonts from `theme.json`.
  - Every page has the same parts in the same places: heading, filters, table, details, buttons, message line.
- **Show both currencies.** Every amount of money is shown in the main and the second currency (section 6).
- **Say what happened.** After every action, the message line under the buttons says what was done, or what is
  wrong and how to fix it. Mistakes are shown next to the box they are about.
- **Show each role only its own pages.** A clerk only sees what a clerk may use (section 3).

## 2. Theme: fonts

`theme.json` has two font styles and three sizes. Each screen element uses one combination:

| Element | Style | Size |
| --- | --- | --- |
| Page heading ("Daily sales") | heading | large |
| Section title, dialog heading | heading | normal |
| Key figures (bill total, still owed, home screen figures) | heading | large |
| Everything else: labels, boxes, group box titles, tables, buttons, navigation | text | normal |
| Hints, notes under a form, footnotes of reports, the hotkey guide's descriptions | text | small |
| Messages under the buttons | text | normal |

The built-in file:

```json
{
  "fonts": {
    "text":    { "family": "Segoe UI", "weight": "normal" },
    "heading": { "family": "Segoe UI", "weight": "bold" }
  },
  "sizes": { "small": 9, "normal": 10, "large": 14 }
}
```

Sizes are in points. A `theme.json` beside the program, in the same shape, replaces any value it gives.

## 3. Main window

```
+--------------------------------------------------------------------------------------------+
| Golden Dragon                          Signed in as mary (Clerk)  [Password] [Sign out] [Lock] |
+------------------+-------------------------------------------------------------------------+
| Home             |  Page heading                                                           |
| Daily sales      |  [filters / search .....................]                              |
| Customers        |  +-------------------------------------------------------------------+  |
| Ingredients &    |  | table                                                             |  |
|   stock          |  |                                                                   |  |
| Recipes & menu   |  +-------------------------------------------------------------------+  |
| Suppliers        |  details or form                                                        |
| Purchasing       |  [Button] [Button]                                     message line     |
| Finance          |                                                                         |
| Reports          |                                                                         |
| Settings         |                                                          F1: hotkeys    |
+------------------+-------------------------------------------------------------------------+
```

The navigation by role:

| Page | Admin | Clerk |
| --- | --- | --- |
| Home (dashboard) | yes | no |
| Daily sales: Bills tab | yes | yes |
| Daily sales: Day summary tab | yes | no |
| Customers: list, add, take payment | yes | yes |
| Customers: statement, void payment | yes | no |
| Ingredients & stock, Recipes & menu, Suppliers, Purchasing, Finance, Reports, Settings | yes | no |

A clerk starts on Daily sales > Bills. The header's **Password** button changes one's own password.

## 4. Pages and dialogs added in version 2

### 4.1 Daily sales > Bills

```
Daily sales                                                         2026-12-01  [<] [Today] [>]
[Bills] [Day summary]
+-- Bills of the day ----------------------+ +-- Bill 14 ------------------------------------+
| No | Room      | Table | Customer | Total | | Room [Main hall      v]   Table [5        v]  |
|  1 | Main hall | 3     |          | ...   | | Customer [Mr Chen, 0912... v]  (optional)   |
|  2 | Room 8    | 1     | Mr Chen  | ...   | | +-------------------------------------------+ |
| .. | (cancelled)                          | | | Dish            Qty  USD     RMB          | |
|                                          | | | Fried rice       2   7.00    50.00        | |
|                                          | | | Oolong tea       3   4.50    30.00        | |
|                                          | | | [dish search..] [ 1 ]  [Add line]         | |
|                                          | | +-------------------------------------------+ |
| Day total  USD 1,234.50 | ¥ 8,890.00     | | Total       USD 11.50 | ¥ 80.00   (large)   |
| [New bill  Ctrl+N]                       | | Paid now    USD [ 5.00 ]   ¥ [ 45.00 ]      |
|                                          | | Still owed  USD 0.00  | ¥ 0.00    (large)   |
|                                          | | Note [.......................]               |
|                                          | | [Save  Ctrl+S] [Save and next  Ctrl+Enter]   |
|                                          | | [Cancel bill...]                message line |
+------------------------------------------+ +-----------------------------------------------+
```

- **The list:** the day's bills, newest at the bottom, with cancelled ones greyed. Picking a bill opens it on the
  right.
- **New bill (Ctrl+N):** starts bill number *next*, with the cursor in Room.
- **Keyboard flow:** Room, Table (only that room's tables), Customer, dish search, quantity, Enter (adds the
  line and goes back to dish search), Paid USD, Paid RMB, Ctrl+S.
- **Lines:** Ctrl and +/− change the quantity of the line the cursor is on. Delete removes the line.
- **Extra charge:** a line whose dish is "Extra charge", with a description and prices typed in.
- **Totals:** total, paid and still owed are worked out as you type.
- **Unpaid bills:** if something is still owed and there is no customer, Save says so and puts the cursor in
  Customer.

### 4.2 Daily sales > Day summary (admins)

This is the version 1 daily sales page, read-only. It has the calendar (green: entered; orange: missing), and the
day's totals per dish and per room, worked out from the bills.

### 4.3 Customers

```
Customers                                   [search ...........]  [ ] Show inactive
| Name      | Phone      | Owes USD | Owes RMB | Oldest unpaid | Status |
| Mr Chen   | 0912...    |   25.00  |  180.00  | 2026-11-20    |        |
[New customer  Ctrl+N] [Edit] [Take payment...] [Statement...] [Deactivate]
Unpaid bills of Mr Chen: 2026-11-20 No 3  USD 25.00 | ¥ 180.00 ...
```

The **Take payment** dialog has two amount boxes (USD and RMB), a method, a date and a note. It shows the bills it
will pay, oldest first, with a box per bill for paying by hand, and what is left as credit.

### 4.4 Settings > Rooms and tables

There are two lists side by side: rooms on the left, and the chosen room's tables on the right. Each has a name
box, and Add, Rename, Move up, Move down, Deactivate and Delete buttons, like the other lists in Settings.

### 4.5 Settings > Users (admins)

```
| Username | Role  | Status   |
[Add user...] [Change role] [Set password...] [Deactivate]
```

### 4.6 Hotkey guide (F1)

A dialog listing every hotkey (FR-X3), grouped as: everywhere, lists and boxes, bills, reports.

## 5. Input

- **Search lists (FR-X1).** Every drop-down list is a search box:
  - Typing shows the items that contain what was typed, anywhere in the name and ignoring capitals.
  - Up and Down move through them, and Enter or Tab picks one.
  - Only items from the list can be picked. Where new items are allowed (customers on a bill), the last entry is
    "Add "<what was typed>"".
- **Numbers (FR-X2).** In any number box, and in a table cell holding a number:
  - Ctrl and + (or Ctrl and =) adds 1.
  - Ctrl and − takes 1 away. Quantities stop at 0.
- **Amounts** are typed as plain numbers ("1250" or "1,250.5"). The currency is shown beside the box, never typed.
- **Dates** use a calendar box that shows 2026-12-01.
- **Tab order** follows reading order: left to right, then top to bottom.

## 6. Money

- Every amount is shown as "US$ 25.00 | CN¥ 180.00": the main currency first, then the second, each with its
  symbol. Forms, labels, table cells, reports, CSV files and PDFs all use this one form, so a table keeps one
  column per amount and lines up the same way with or without a second currency.
- Without a second currency, only the main amount is shown, as in version 1.
- An amount kept only in the main currency is converted for the second at the rate of its own day (a report: the
  last day of its period). Without a rate it says "CN¥ no rate", and the home screen asks for today's rate.
- Amounts recorded in both, such as dish prices, bills and customer payments, show both figures as recorded.

## 7. Messages

- The message line is red for a problem and dark for a result. It names the thing and says what to do: "Choose a
  customer: USD 6.50 is still owed on this bill."
- Questions that change data ("Cancel bill 14?") use a confirmation box. Nothing is deleted without one.
