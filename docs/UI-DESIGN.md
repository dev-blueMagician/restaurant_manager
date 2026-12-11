# Restaurant Manager: screen design

How the screens look and behave from version 2 on (FR-X4). The requirements are in
[REQUIREMENTS.md](REQUIREMENTS.md) and the terms in [GLOSSARY.md](GLOSSARY.md).

## 1. Principles

- **Fast entry first.** The most frequent jobs are entering a bill and taking a payment. They are reached in one
  click or one key, they never need the mouse, and they keep the cursor where the next thing goes.
- **Type to find.** No one scrolls through a long list. Every choice list filters as you type (section 5).
- **One look everywhere.**
  - All texts come from `texts/en.json` (and `en.additions.json` for those added after version 2), and all fonts
    from `theme.json`.
  - Every page has the same parts in the same places: heading, filters, table, details, buttons, message line.
- **Show all three currencies.** Every amount of money is shown in 内货, 外货1 and 外货2, each in its colour
  (section 6).
- **Say what happened.** After every action, the message line under the buttons says what was done, or what is
  wrong and how to fix it. Mistakes are shown next to the box they are about.
- **Show each role only its own pages.** A clerk only sees what a clerk may use (section 3).

## 2. Theme: fonts, colours and icons

The look is warm and clear: a dark sidebar, white cards on a light grey page, and one brand colour (orange) for the
main action on each screen. Everything comes from two files built into the program:

- `resources/theme.json`: the fonts, the colours and the chart colours. A `theme.json` beside the program, in the
  same shape, replaces any value it gives.
- `resources/style.qss`: how each kind of widget looks, using the colours by name (`@primary`). The program fills
  the names in from `theme.json` when it starts.

The program uses Qt's Fusion style under the style sheet, so it looks the same on every Windows PC.

### 2.1 Fonts

Two font styles and three sizes. Each screen element uses one combination:

| Element | Style | Size |
| --- | --- | --- |
| Page heading ("Daily sales") | heading | large |
| Section title, dialog heading | heading | normal |
| Key figures (bill total, still owed, home screen figures) | heading | large |
| Everything else: labels, boxes, card titles, tables, buttons, navigation | text | normal |
| Hints, notes under a form, the comparison under a home figure, footnotes of reports | text | small |
| Messages under the buttons | text | normal |

Sizes are in points: small 9, normal 10, large 14, all in Segoe UI. The style sheet sets no fonts.

### 2.2 Colours

| Name | Colour | Used for |
| --- | --- | --- |
| `primary` | orange `#E8590C` | Main buttons, the selected tab and navigation item, focus, the calendar's bar |
| `primaryHover`, `primaryPressed`, `primaryTint` | darker and paler orange | Hover and pressed states, the user chip, hover backgrounds |
| `sidebar`, `sidebarHover`, `sidebarActive` | dark slate `#1E2533` | The sidebar, the brand banner, tooltips |
| `sidebarText`, `sidebarTextActive` | grey-blue, white | Sidebar text and icons |
| `page` | light grey `#F3F4F6` | Window and page background |
| `surface` | white | Cards, tables, boxes |
| `border`, `borderStrong`, `gridline` | greys | Card and box borders, table lines |
| `text`, `heading`, `muted` | near-black, black, grey | Text, headings and figures, hints and column headers |
| `selection`, `altRow`, `tableHeader` | pale orange, off-whites | Selected rows, every other row, column headers |
| `success` | green `#2B8A3E` | "Saved" messages, paid bills, nothing owed, credit |
| `warning` | dark orange | Bills and customers that owe |
| `danger` | red `#C92A2A` | Error messages, still owed, overdue, delete and void buttons |
| `info`, `teal`, `violet` | blue, teal, violet | The coloured stripes of the home screen's figure cards |

The charts use the `chart` list in order: orange, teal, blue, violet, amber, green, raspberry, grey.

### 2.3 Components

- **Sidebar.** The logo and program name at the top, one row per page with a line icon, the version at the
  bottom. The page shown has a lighter background, white text and an orange bar on its left.
- **Header.** White, with the restaurant's name on the left. On the right: who is signed in, in an orange chip,
  then Hotkeys, Password, Sign out and Lock as quiet buttons with icons.
- **Cards.** Group boxes are white cards with rounded corners and their title inside, in grey. The home screen's
  four figure cards each have a coloured stripe on top, a large figure, and a small line comparing it.
- **Buttons.** A button's look follows its name, so new screens get it without extra code:
  - **primary** (orange, white text): saving, adding, starting something new, and confirming, such as Sign in,
    Post or Take payment
  - **danger** (red outline): Delete, Void, Reverse, Remove and Cancel bill
  - **ghost** (no border): the header's buttons
  - **normal** (white with a grey border): everything else.
- **Boxes.** White with a grey border and rounded corners; the border turns orange while the box has the cursor.
- **Tables.** White, with grey column headers, every other row slightly tinted, and the selected row pale orange.
  Statuses are coloured: paid in green, owing in orange, still owed and overdue in red, cancelled rows in grey.
- **Messages.** A rounded band under the form: red on pale red for errors, green on pale green for the rest.
- **Still owed** on a bill is red while something is owed, and a green "Nothing" once it is paid.
- **Brand banner.** The sign-in, set-up, activation and lock windows start with a dark band holding the logo and
  the program's name.

### 2.4 Small windows

Every screen works in the window's first size, 1200 by 720, and on a smaller screen nothing is squeezed:

- A page that doesn't fit scrolls (the page's minimum size decides, not its preferred size).
- A tab taller than the rest of its page, such as Settings > General or Stock in & out, scrolls inside its tab, so
  the tabs stay in view.
- Tables keep room for a header and four rows, and the reports list is as wide as its longest name.

### 2.5 Icons

The icons are simple line drawings made for this program, in `resources/icons` as SVG files on a 24-point grid.
They are drawn in theme colours when the program starts (the word `currentColor` in a file is replaced with the
colour). `logo.svg` is the program's logo, a bowl with chopsticks on orange; `app.ico` holds it at every size
Windows uses, for Explorer and the taskbar.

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

There are three currencies (section 15.3 of the requirements), each with its own colour, from `theme.json`:

| Currency | Colour | Theme name |
| --- | --- | --- |
| 内货 (A) | blue | `currencyA` |
| 外货1 (B) | red | `currencyB` |
| 外货2 (C) | green | `currencyC` |

- Every amount is shown as "180元 | $ 5.50 | RMB 40.50": A, then B, then C, each with its symbol and in its colour.
  A Chinese symbol, such as 元, follows the amount. Forms, labels and table cells colour each part (`currencyui.h`:
  `setMoneyText()` for a label, `colorMoney()` for a table); CSV files and PDFs show the same text without colour.
- The home screen's revenue cards put the three amounts one under another, as they are too wide side by side.
- Boxes for an amount in one currency, such as the three "Paid now" boxes of a bill, have the currency's name
  beside them in its colour, and type in its colour.
- An amount kept only in A is converted for B and C at the rate of its own day. Without a rate it says "no rate",
  and the home screen asks for today's rate.
- Amounts recorded in all three, such as dish prices, bills and customer payments, show their figures as recorded.
- **Reports** show one currency at a time. Three buttons, 内货, 外货1 and 外货2, in the currencies' colours, sit
  under the period; the chosen one is filled with its colour.
- **Settings > Currencies** shows a coloured dot, the name and the symbol of each currency, and beside them the rate
  lists of 外货1 and 外货2, each in a box with a top edge in the currency's colour.

## 7. Messages

- The message line is red for a problem and dark for a result. It names the thing and says what to do: "Choose a
  customer: USD 6.50 is still owed on this bill."
- Questions that change data ("Cancel bill 14?") use a confirmation box. Nothing is deleted without one.
