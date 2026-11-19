# Mock development key pair

This folder holds the **mock** vendor key pair that development builds use. It is committed on purpose, so the
project can be built and activated from the repository alone.

| File | What it is |
| --- | --- |
| `vendor_private.key` | The private key, encrypted with the passphrase `mock-vendor-passphrase-2026` |
| `vendor_public_key.txt` | The matching public key line, which is in `src/core/licence/vendorpublickey.h` |
| `issued_keys.csv` | RMKeygen's log of the keys issued with it |

## Activating another PC for development

Each PC needs its own licence key, because a key is made for one machine code. All of this works without
internet.

On the PC to activate:

1. Build the project there (see the main README), or unzip a release from `tools\package.ps1` there.
2. Start `RestaurantManager.exe`. With no licence yet, it opens **Activate Restaurant Manager** and shows this PC's
   machine code: 20 letters and digits, such as `1GHB9-2GWCQ-EZYSS-S8QQD`. Press **Copy**, or write it down.

On any PC that has the repository and a built `RMKeygen.exe` (it can be the same PC):

3. Start `build\bin\RMKeygen.exe` and choose **Open key file...**. Pick `RMKeygen\vendor_private.key` in the
   repository.
4. Under **Issue**, choose **Licence key, from a machine code**.
5. Paste the machine code into **Code from the restaurant**. Write a note for the log that says which PC it is, such
   as "Laptop, development".
6. Press **Issue**. When asked for the passphrase, give `mock-vendor-passphrase-2026`.
7. The key appears under **Result**. Press **Copy**, or **Save as file...** to save it as `licence.key`.

Back on the PC to activate:

8. Paste the key into **Licence key**, or press **Load from file...** and pick the saved file. Press **Activate**.

Good to know:

- The app saves the key as `licence.key` in its data folder. A data folder set with `RESTAURANT_DATA_DIR` has its
  own `licence.key`, so the app asks again there. Paste the same key: it is valid for that PC in any data folder,
  so keep it somewhere handy.
- RMKeygen adds a line to `issued_keys.csv` in this folder. Commit it, so the log of issued keys stays complete.
- The machine code changes if Windows is reinstalled or the system disk is replaced or reformatted. The old key
  then stops working; issue a new one for the new code.
- These keys only work in builds that have the mock public key. After the switch to a real key pair, issue keys
  from the real key file instead, in the same way.
- A password reset code (for a forgotten password) is issued in the same way: choose **Password reset code** in
  step 4, and paste the 30-character reset request that the app shows after **Forgot password...** on the sign-in
  screen. Tick the box that you have confirmed who is asking.

**Anyone who can read this repository can issue licence keys that builds with this public key accept.** That is
fine for development and nothing else. Before the app goes to any restaurant:

1. Create a real key pair in RMKeygen with a secret passphrase. RMKeygen saves it in `Documents\RMKeygen` by
   default, outside the repository. Keep it there, or anywhere else that isn't the repository.
2. Put its public key line into `src/core/licence/vendorpublickey.h`, rebuild, and run the tests.

Keys issued with this mock pair then stop working. `.gitignore` lets only the files in this folder through, so a
real key file or log anywhere else in the repository is still left out.
