# Glossary

This explains the words Restaurant Manager uses, in plain language, for people who don't work in accounting or
restaurant management. The examples use NT$ as the main currency and Chinese yuan (CN¥) as the second, at
1 CN¥ = NT$ 4.50.

## Balance

**What is still owed right now**, after everything recorded so far has been counted. A balance is always between
the restaurant and one other party.

- **A customer's balance** is what that customer still owes the restaurant. It is their bills that aren't fully
  paid yet, less any money they paid that hasn't been used yet (see *Credit*).
- **A supplier's balance** is what the restaurant still owes that supplier. It is their deliveries that aren't
  fully paid yet, less any returns and less any credit the restaurant has with them.

Example: Mr Chen eats twice without paying, bills of NT$ 300 and NT$ 200. Later he pays NT$ 400. His balance is
NT$ 100, which he still owes.

Things to know:

- **In two currencies**, a customer's balance shows as "NT$ 100 | CN¥ 22.22". These are **the same debt shown
  in each currency**, not two debts. The customer pays one or the other, or part in each.
- **A supplier's balance is kept separately for each currency.** An invoice in US dollars is owed and paid in US
  dollars.
- **On a statement**, the *opening balance* (or *balance brought forward*) is the balance on the day before the
  period starts. The *running balance* is the balance after each line.
- **A balance of zero** means nothing is owed either way.

## Credit

This word has two meanings, and they point in opposite directions.

1. **In everyday speech, "on credit" (or "on account") means "take it now, pay later".** In this app, that is a
   bill that isn't fully paid. The customer must be named on it, and what they still owe goes into their
   balance. Accountants call this *accounts receivable*. The app keeps these on the **Customers** page.

2. **On the app's screens, "credit" means money held for someone that hasn't been used yet.** Credit makes a
   balance smaller.
   - **Customer credit** comes from a customer paying more than their bills, or paying in advance. It is used up
     automatically on their next bills.
   - **Supplier credit** comes from the restaurant paying a supplier more than it owed, or returning goods that
     were already paid for. It is used up automatically on that supplier's next deliveries.

   Credit is kept in the currency it was paid in.

Example: Mr Chen owes nothing and leaves NT$ 1,000 at the counter for future meals. His credit is NT$ 1,000. His
next bill, NT$ 350, is paid from it, so his credit drops to NT$ 650.

In short, *a balance* is what someone owes, and *credit* is money of theirs the restaurant is holding.

## Void

**To cancel a payment or an expense that was entered by mistake or didn't really happen, without erasing it.**

- **You give a reason** when you void something. The entry then stays in the list, marked *Voided*, with that
  reason, and the audit log records who voided it and when.
- **A voided entry is left out** of every total, balance and report.
- **Whatever it paid is owed again.** If a voided customer payment had paid two bills, those bills show as unpaid
  again, unless the customer has other credit to cover them.
- **A void can't be undone.** If something was voided by mistake, enter it again.
- **Only an admin can void** a customer payment.

Payments are voided rather than deleted so the records keep a full history. No money can disappear from the books
without a trace.

The same idea under other names:

- **A bill is *cancelled*.** It needs a reason, stays on the day's list marked cancelled, and is left out of
  sales and balances.
- **A delivery or a return is *reversed*.** Its stock and money are taken back by an opposite entry.
