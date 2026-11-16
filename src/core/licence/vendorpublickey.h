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
#define RM_VENDOR_PUBLIC_KEY "0000000000000000000000000000000000000000000000000000000000000000"

#endif
