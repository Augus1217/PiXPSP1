# The signing key of the port

The test root and the signer every PiXP card is signed with: the catalogs of the setup source (`nt5.cat`,
`nt5inf.cat` and the others) and of the update packages, made by `tools/xpmakecat.pl`. GUI setup installs
`testroot.cer` as a root of the system, so the files of a card verify there.

| File | |
|---|---|
| `testroot.cer`, `testroot.key` | the root, *PiXP Test Root* (DER) and its private key (PEM) |
| `signer.cer`, `signer.key` | the signer under it, *PiXP Test Signer*, with the usages XP's driver policy asks for, and its private key |

**The private keys are public, on purpose** (decided 2026-12-17): this is a test key, as the test certificate
of a Windows build lab was. Anybody can build a card or an update that an installed PiXP system takes as
signed, and nobody depends on one machine holding the key. It follows that a signature under this root says
which files a catalog was made of and nothing about who made it: do not read it as an endorsement.

The build copies these to `obj/xp/sign` (`build/make-xpsetupcard.sh`) and signs with them. For drivers that
are not part of the port there is a second key, equally public, in `sdk/driversign`, so that the port's own
files and the drivers of others stay distinguishable by their signer.

RSA 2048 with SHA-1 (XP SP1 knows no SHA-2), valid 2000 to 2049.

## What the roots are trusted for

Since 2026-12-31 GUI setup gives *PiXP Test Root* and the developer test root of `sdk/driversign` three usages in
the machine's root store, and no other: code signing, Windows hardware driver verification and Windows system
component verification, the usages their signers have (`ported/base/ntsetup/syssetup/cmdline.c`,
`PixpRestrictTestRoots`). Before that they were roots for every purpose, and since their private keys are in
this repository, anybody could issue a certificate that an installed system accepted for any HTTPS site, signed
download or signed mail.

What remains, and cannot be helped while the keys are public: a catalog, a driver or a program signed under
these roots says nothing of who made it. A system installed from an earlier card keeps the roots unrestricted
until it is installed again, or until the usages are set on the two certificates by hand (the Certificates
console, the properties of each, "Enable only the following purposes").
