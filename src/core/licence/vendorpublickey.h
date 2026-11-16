#ifndef RM_VENDORPUBLICKEY_H
#define RM_VENDORPUBLICKEY_H

// The vendor's Ed25519 public key, built into RestaurantManager.exe (FR-L6). It is public, so it is safe to
// commit. The matching private key stays with the vendor and is never committed.
//
// RMKeygen shows the line to paste here when it creates the vendor key pair. After changing it, rebuild the
// app; every restaurant then needs a new licence key.
//
// All zeros is the placeholder for a build without a vendor key. Such a build accepts no licence key at all.
// (The all-zero value is a weak Ed25519 key that anyone could forge signatures for, so it is never used.)
//
// This is a MOCK development key pair, made on 2026-11-15 with a passphrase that isn't secret. Replace it with a
// real key pair before the app is given to any restaurant.
#define RM_VENDOR_PUBLIC_KEY "b6828678038c96a0be2ee6bdc7b84538245d599c908f19cab7571da44fdefd08"

#endif
