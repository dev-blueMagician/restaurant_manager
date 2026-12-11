# Glossary

This explains the words Restaurant Manager uses, in plain language, for people who don't work in accounting or
restaurant management. Words in *italics* have their own entry. The examples use 内货, the home currency, written 元
(such as 300元), and 外货2, Chinese yuan, written RMB, at 1 RMB = 4.50元.

If a word you know isn't here, look under **Words you may have used** at the end: the app may call it something
else.

---

## A

**Admin.** A *user* who can do everything: see every page and report, change settings, manage users, change
prices on bills, and void payments. There is always at least one active admin. Compare *clerk*.

**Audit log.** A list of every change made in the app: what changed, when, and which user did it. It can't be
edited. It is in Settings > Audit log.

**Average bill.** A room's revenue divided by its number of bills, in the Sales by room report.

**Average cost.** What one unit of an *ingredient* has cost on average, across all the stock bought. When new
stock comes in at a different price, the average moves towards it. The app uses it to value stock and to work
out *food cost*.

## B

**Backup.** A copy of all the restaurant's data in one file. The app makes one each day by itself, and an admin
can make one on a USB stick in Settings > Backup. A backup can be *restored* later.

**Balance.** What is still owed right now, after everything recorded so far has been counted. A balance is always
between the restaurant and one other party.

- **A customer's balance** is what that customer still owes the restaurant. It is their bills that aren't fully
  paid yet, less any money they paid that hasn't been used yet (see *credit*).
- **A supplier's balance** is what the restaurant still owes that supplier. It is their deliveries that aren't
  fully paid yet, less any returns and less any credit the restaurant has with them.

Example: Mr Chen eats twice without paying, bills of 300元 and 200.元 Later he pays 400.元 His balance is
100,元 which he still owes.

- In the three currencies, a customer's balance shows as "100元 | $ 3.13 | RMB 22.22". These are **the same debt
  shown in each currency**, not three debts. The customer pays in any one of them, or part in several.
- A supplier's balance is kept separately for each currency. An invoice in US dollars is owed and paid in US
  dollars.
- On a *statement*, the *opening balance* (or *brought forward*) is the balance before the period starts, and the
  *running balance* is the balance after each line.

**Base unit.** The smallest unit the app counts an ingredient in: grams, millilitres or pieces. Stock is kept in
the base unit so that sums are exact. You see a *display unit* such as kg or L.

**Bill.** What one table or customer ordered and paid, entered on Daily sales > Bills. A bill has:

- a **number**, which starts at 1 each day and is never used twice
- a *room* and *table*, both optional (a takeaway has neither)
- a *customer*, optional, but needed when the bill isn't fully paid
- its **lines**: the dishes, how many of each, and their prices in all three currencies, plus any *extra charges*
- the **total**, **paid now** and **still owed**, in all three currencies.

Saving a bill adds its dishes to the day's sales and takes the ingredients their recipes use out of stock. In
other places this is called a check, a ticket, a receipt or a *voucher*.

**Business day.** The day a sale or delivery belongs to. Each bill, delivery and stock entry has one.

## C

**Cancel (a bill).** To take a bill out of the day's sales and out of the customer's balance, because it was a
mistake. It needs a reason. A cancelled bill stays on the day's list, greyed and marked cancelled, and keeps its
number. Clerks can cancel bills of today; admins can cancel older ones until a *stock count* closes the day.

**Catalogue.** The items a supplier sells, each with its pack size and last price, such as "Rice, bag of 25 kg,
900元". Purchase orders and deliveries are made from it.

**Category.** A group, for sorting. Ingredients have categories (Meat, Vegetables...), dishes have menu categories
(Starters, Mains...), and expenses have expense categories (Rent, Wages...). They are edited in Settings > Lists
and on the Recipes & menu page.

**Clerk.** A *user* who only enters bills and takes customer payments. A clerk:

- can enter and change bills of today only, at the menu prices
- can add customers and take their payments
- can't see figures, reports, stock, costs, suppliers or settings, or void payments.

Compare *admin*.

**Closing balance.** The *balance* at the end of a statement's period.

**Cost (of a dish).** What the ingredients in one portion cost, from its *recipe* at the *average cost* of each
ingredient. See *food cost*.

**Count, stock count.** Counting what is really on the shelves, and entering it on the Stock page. When a count is
*posted*, the app corrects the stock to what was counted and records the difference. A posted count **closes**
its day and every day before it: their sales, bills and stock can no longer change, so the count stays right.

**Credit.** This word has two meanings, and they point in opposite directions.

1. In everyday speech, **"on credit"** (or *on account*) means "take it now, pay later". In this app that is a
   bill that isn't fully paid. The customer must be named on it, and what they still owe goes into their
   *balance*. Accountants call this *accounts receivable*. The app keeps these on the **Customers** page.
2. **On the app's screens, "credit" means money held for someone that hasn't been used yet.** Credit makes a
   balance smaller.
   - **Customer credit** comes from a customer paying more than their bills, or paying in advance. It is used up
     automatically on their next bills.
   - **Supplier credit** comes from the restaurant paying a supplier more than it owed, or *returning* goods that
     were already paid for. It is used up automatically on that supplier's next deliveries.

   Credit is kept in the currency it was paid in.

Example: Mr Chen owes nothing and leaves 1,000元 at the counter for future meals. His credit is 1,000.元 His
next bill, 350,元 is paid from it, so his credit drops to 650.元

In short, *a balance* is what someone owes, and *credit* is money of theirs the restaurant is holding.

**Currency.** The money something is in. The app always has three, each shown in its own colour:

- **内货** (A, blue, written 元) is the home currency: New Taiwan dollars on a new install. The accounts are kept
  in it: costs, stock value, supplier balances, expenses and profit.
- **外货1** (B, red, written $) is US dollars.
- **外货2** (C, green, written RMB) is Chinese yuan.

Customers can pay in any of them, dishes have a price in each, and every amount is shown in all three. Only the
names and symbols can be changed, in Settings > Currencies. A supplier's invoice is in the supplier's own currency,
converted at that day's *exchange rate*.

**Customer.** Someone who eats on account: a regular, a company, a hotel. Customers are only needed for bills that
aren't paid in full. They are on the Customers page, with their phone number and other contact details.

**Customer payment.** Money a customer pays towards what they owe, taken on the Customers page with **Take
payment**. It can be in any of the three currencies, or several. It pays their oldest unpaid bills first, unless you tick the
bills to pay. Anything left over is their *credit*.

## D

**Day summary.** The admins' tab on Daily sales: a calendar of the days with sales, and the chosen day's totals by
dish and by room, added up from its bills. It can't be edited; change the bills instead.

**Delivery.** Goods arriving from a supplier, entered with the supplier's invoice. Posting a delivery adds the
goods to stock at the price paid, and adds what is owed to the supplier's *balance*. Also called a receipt or
goods received.

**Display unit.** The unit you see and type an ingredient in, such as kg, L, a bottle or a tray. See *base unit*.

## E

**Exchange rate.** How much of the main currency one unit of another currency is worth on a given day, such as
"1 外货2 = 4.50 内货". Rates for 外货1 and 外货2 are entered in Settings > Currencies, one a day at most. An amount
kept only in 内货 is shown in the others at the rate of its own day; the latest rate on or before that day is used.
A report shown in another currency converts at the rate on the last day of its period.

**Expense.** Money spent on something other than ingredients: rent, wages, electricity, repairs. Entered on the
Finance page.

**Extra charge.** A line on a bill that isn't a dish, such as a room fee or a catering order, with a description
and prices typed in. Extra charges count as the day's other revenue.

## F

**Food cost.** What the ingredients of the food sold cost. As a percentage, it is that cost divided by the sales
of the dishes: 30% means 30元 of ingredients for every 100元 of dishes sold. The *target* food cost is set in
Settings > General, and dishes above it are flagged.

## G

**Gross margin.** A dish's price less its cost: what is left over to pay for everything else.

## I

**Ingredient.** Anything bought to make dishes: rice, pork, oil, tea leaves. Each has a unit, a category, a
storage place and a *reorder level*.

## L

**Licence key.** A code that lets the app run on one PC. It is made by the vendor from the PC's *machine code*.

**Low stock.** An ingredient at or below its *reorder level*. It is listed on the home screen with a suggested
order.

## M

**Machine code.** A code of 20 letters and digits that identifies this PC, shown when the app asks for a licence
key. It changes if Windows is reinstalled.

**Menu engineering.** A way to sort dishes by how popular and how profitable they are (Dish performance report):

- **Star**: popular and profitable. Keep it as it is.
- **Plowhorse**: popular, but earns little a portion. Look at its price or cost.
- **Puzzle**: earns well, but few people order it. Promote it.
- **Dog**: unpopular and earns little. Consider taking it off the menu.

**Movement (stock movement).** One line in the *stock ledger*: stock coming in or going out, with its date,
quantity, value and reason.

## O

**On account.** Eating now and paying later: a bill that names a *customer* and isn't fully paid. See *credit*.

**Opening stock.** What was on the shelves when you started using the app, entered once for each ingredient with
its value.

**Other revenue.** Takings that aren't for a dish: the *extra charges* on bills.

## P

**Paid now.** What the customer paid when the bill was entered, in each currency. See *still owed*.

**Payable.** A delivery the restaurant hasn't fully paid for yet, with the date it is due. The home screen lists
those overdue or due within a week.

**Payment method.** How money was paid: cash, bank transfer, card, cheque or other.

**Portion.** One serving of a dish. Recipes are written for one portion.

**Post.** To make something final, so that it counts: a delivery, a return or a stock count. Posted entries can't
be edited; they can be *reversed*.

**Prep recipe.** Something made in the kitchen from ingredients and then used in dishes, such as a sauce or a
stock. It has its own recipe and yield, such as "makes 1 L".

**Purchase order.** A list of what to order from a supplier. It can be printed, or saved as a PDF to send. When the
delivery comes in, it is entered against the order.

## R

**Recipe.** The ingredients and prep recipes that go into one portion of a dish, with their quantities and
*yields*. The app uses it to take stock out when dishes are sold, and to work out the dish's *cost*.

**Reorder level.** The stock level of an ingredient at which it is time to order more.

**Restore.** To put a *backup* back, replacing the current data. The current data is saved first, just in case.

**Return.** Goods sent back to a supplier, for example because they were spoiled. It takes them out of stock and
reduces what is owed, or becomes *credit* with the supplier if the delivery was already paid.

**Revenue.** What was charged for sales. Bills record it in all three currencies as charged.

**Reverse.** To undo a posted delivery, return or stock entry with an exactly opposite entry, so the original
stays visible. Compare *void* and *cancel*.

**Room.** A dining room or area of the restaurant, such as Main hall, Room 8 or the terrace. Each *table* belongs
to one room. They are set up in Settings > Rooms and tables.

## S

**Second currency.** 外货1 or 外货2. See *currency*.

**Statement.** A list of everything between the restaurant and one supplier or one customer over a period, with a
running *balance*. It can be printed, saved as PDF or exported to a spreadsheet (CSV).

**Still owed.** What is left to pay on a bill: its total less what was paid, in each currency. The three figures are
the same amount, so paying any one of them settles it. A bill counts as paid when less than one cent (one minor
unit) is left in any of its currencies.

**Stock ledger.** The full history of every ingredient going in and out. It can't be edited, so the stock on hand
is always the sum of its lines.

**Stock on hand.** How much of an ingredient the app thinks is on the shelves now. A *stock count* corrects it.

**Stock value.** What the stock on hand is worth at its *average cost*.

**Supplier.** A business the restaurant buys from, with its contact details, payment terms, currency and
*catalogue*.

**Supplier tier.** A grade (Gold, Silver, Bronze) given to suppliers by their share of what the restaurant spends,
to see which ones matter most.

## T

**Table.** A table in a *room*, such as 5 or A1, optionally with its number of seats.

**Theoretical against actual usage.** A report comparing what the recipes say should have been used (from sales)
with what really went out (from deliveries and stock counts). A big difference points to waste, theft, mistakes
or wrong recipes.

## U

**User.** A person who signs in to the app, with their own username and password, as an *admin* or a *clerk*. The
audit log records who did what.

## V

**Void.** To cancel a payment or an expense that was entered by mistake or didn't really happen, without erasing
it.

- You give a reason. The entry stays in the list, marked *Voided*, with that reason, and the audit log records
  who voided it and when.
- A voided entry is left out of every total, balance and report.
- Whatever it paid is owed again. If a voided customer payment had paid two bills, those bills show as unpaid
  again, unless the customer has other credit to cover them.
- A void can't be undone. If something was voided by mistake, enter it again.
- Only an admin can void a customer payment.

Payments are voided rather than deleted so the records keep a full history: no money can disappear from the books
without a trace. The same idea is called *cancel* for a bill and *reverse* for a delivery or a return.

## W

**Waste.** Stock thrown away, such as spoiled vegetables or a dropped tray, entered on the Stock page with a reason.
It is taken out of stock and shows in the Waste report.

## Y

**Yield.** How much of an ingredient is usable after preparing it. Prawns with a 90% yield lose 10% to peeling, so
the recipe takes out a little more than it uses. A prep recipe's yield is how much one batch makes.

---

## Words you may have used

| You may say | The app says | Why |
| --- | --- | --- |
| Voucher | **Bill** | In restaurants a voucher usually means a gift coupon, so the record of what a table ordered is a bill. |
| Purchased (on a voucher) | **Paid now** | What the customer paid when the bill was made. |
| Outstanding amount | **Still owed** | The total less what was paid. |
| Credit management (with customers) | **Customer accounts** on the **Customers** page | Customers who pay later, and their balances. |
| Currency A, B and C; neihuo, waihuo | **内货**, **外货1** and **外货2** | The home currency and the two foreign ones, in blue, red and green. |
| User (as opposed to admin) | **Clerk** | Everyone who signs in is a user; a clerk is the limited kind. |
| Statistics | **Reports** | |
| Room number, table number | **Room**, **table** | Rooms have names, such as Main hall, as well as numbers. |
