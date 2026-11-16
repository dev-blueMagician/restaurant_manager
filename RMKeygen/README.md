# Mock development key pair

This folder holds the **mock** vendor key pair that development builds use. It is committed on purpose, so the
project can be built and activated from the repository alone.

| File | What it is |
| --- | --- |
| `vendor_private.key` | The private key, encrypted with the passphrase `mock-vendor-passphrase-2026` |
| `vendor_public_key.txt` | The matching public key line, which is in `src/core/licence/vendorpublickey.h` |
| `issued_keys.csv` | RMKeygen's log of the keys issued with it |

To issue a licence key or a reset code for development, start `RMKeygen.exe`, choose **Open key file...**, pick
`vendor_private.key` here, and give the passphrase above.

**Anyone who can read this repository can issue licence keys that builds with this public key accept.** That is
fine for development and nothing else. Before the app goes to any restaurant:

1. Create a real key pair in RMKeygen with a secret passphrase. RMKeygen saves it in `Documents\RMKeygen` by
   default, outside the repository. Keep it there, or anywhere else that isn't the repository.
2. Put its public key line into `src/core/licence/vendorpublickey.h`, rebuild, and run the tests.

Keys issued with this mock pair then stop working. `.gitignore` lets only the files in this folder through, so a
real key file or log anywhere else in the repository is still left out.
