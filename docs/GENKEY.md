# genkey.pl — Windows product keys

`tools/genkey.pl` generates Windows XP SP1 product keys (CD keys) and recommends one
from an options file (`tools/genkey.opt`). It is a host-side Perl script: it needs
Perl 5 with `Math::BigInt` and `Digest::SHA` (both in core Perl).

## Synopsis

```
tools/genkey.pl [-n COUNT] [-c CHANNEL] [-s SEQUENCE] [-u UPGRADE] [-k SET] [-v]
tools/genkey.pl -V KEY [-k SET]
tools/genkey.pl -d KEY [-k SET]
tools/genkey.pl -f FILE [-p PRODUCT] [-n COUNT] [-v]
tools/genkey.pl -f FILE -l
```

## Options

| Option | Meaning |
|---|---|
| `-n COUNT` | Number of keys to print (default 1). |
| `-c CHANNEL` | Channel ID, 0..999 (default 339, the channel of this distribution). |
| `-s SEQUENCE` | Sequence number, 0..999999 (default random). |
| `-u UPGRADE` | Upgrade flag, 0 or 1 (default 0). |
| `-k SET` | Key set ID (5 digits, e.g. `00044`; default `00044`). Numeric IDs are padded to 5 digits. |
| `-v` | Verify each key with the same check before printing it, and print its data, hash, signature and product ID. |
| `-V KEY` | Verify KEY and print its data and hash. Exit status 0 if valid, 1 if invalid. |
| `-d KEY` | Decode KEY and print its channel, sequence, upgrade, hash and signature. Exit status 0 if valid, 1 if invalid. |
| `-f FILE` | Read an options file (see below). |
| `-p PRODUCT` | The `[PRODUCT]` section of the options file to recommend a key for (default: the first product section). |
| `-l` | With `-f FILE`: list the product sections of the file and exit. Without `-f`: list the built-in key sets and exit. |
| `-h`, `--help` | Print usage. |

## Key sets

The key set ID is the BID/BINK resource ID of `pidgen.dll`. Each set has its own
elliptic curve and public key; a key made for one set is only valid for that set.

| Set | Product |
|---|---|
| `00044` | Windows XP Professional (retail) — default |
| `00045` | Windows XP Professional (OEM) |
| `00046` | Windows XP Professional (VLK) |
| `00047` | Windows XP Professional (VLK OEM) |
| `00042` | Windows XP Home (retail) |
| `00043` | Windows XP Home (OEM) |
| `00040` | Windows XP Professional Evaluation |
| `00041` | Windows XP Professional Evaluation (OEM) |
| `00002` | Windows 98 (retail) |
| `00003` | Windows 98 (OEM) |
| `00000` | Windows CE Platform Builder 3 |
| `00001` | Windows CE .Net Platform Builder 4 |
| `00008` | PLUS! for Windows XP |
| `00009` | PLUS! for Windows XP (OEM) |
| `00010` | Windows 2000 Server |
| `00018` | Windows 2000 Professional |
| `00019` | Windows 2000 Server / Professional |
| `00012` | Office Communicator 2007 |
| `00024` | Office for Mac 2004 / 2008 |
| `00025` | Office for Mac 2004 / 2008 (OEM) |

## Options file format

An options file is INI-like: `[section]` headers, `key=value` lines, `#` or `;`
comments, and blank lines ignored. `[defaults]` is special and names the roots that
relative paths are resolved against:

| Key | Meaning |
|---|---|
| `tree` | The NT source tree root (where the `.pub` public keys are). |
| `cd` | The CD's files root (where `setupt.ini` is). |

Each product section names the files the tool reads to recommend a key and the key
to use:

| Key | Meaning |
|---|---|
| `set` | Key set ID (e.g. `00044`). |
| `channel` | Channel ID (the `BBB` of the product ID). |
| `dd` | Public key index (the `DD` of the product ID). |
| `rpc` | OS family constant (the `AAAAA` of the product ID). |
| `upgrade` | Upgrade flag, 0 or 1 (default 0). |
| `pub` | Path to the `.pub` public key of the set, relative to `tree` (or absolute). |
| `setupp` | Path to the media's `setupt.ini`, relative to `cd` (or absolute). |

When `pub` is present and readable, the tool parses the SHORTSIGPUBKEY blob and
checks that the key index equals `dd` and that K matches the set's public point; a
mismatch is an error. When `setupp` is present and readable, the tool reads its
`Pid=` line and uses the first 5 digits as the RPC for the product ID. If either
file is missing, the tool warns and falls back to the built-in data.

## Examples

Generate one key for the default distribution (channel 339, set `00044`):

```
$ perl tools/genkey.pl
```

Generate five keys:

```
$ perl tools/genkey.pl -n 5
```

Generate a key with a fixed sequence and channel, and print its details:

```
$ perl tools/genkey.pl -c 640 -s 123456 -u 0 -k 00044 -v
```

Generate a Windows 98 key:

```
$ perl tools/genkey.pl -k 00002 -v
```

Generate a Windows 2000 Professional key:

```
$ perl tools/genkey.pl -k 00018 -v
```

Verify a key against a set:

```
$ perl tools/genkey.pl -V KD3FD-BKD68-MTKWY-WYQVV-86VHY -k 00044
valid: data 0x287335c8, hash 0x9d7f1a1
```

Decode a key:

```
$ perl tools/genkey.pl -d KD3FD-BKD68-MTKWY-WYQVV-86VHY -k 00044
channel 339, sequence 319524, upgrade 0, hash 0x9d7f1a1, signature 0x3a7b6e61834c3b (valid)
```

List the products of an options file:

```
$ perl tools/genkey.pl -f tools/genkey.opt -l
Windows XP Professional (retail)
Windows XP Professional (OEM)
...
Office for Mac 2004 / 2008
```

Recommend a key from an options file:

```
$ perl tools/genkey.pl -f tools/genkey.opt -p 'Windows 98 (OEM)' -v
  read .../00003.pub: key index 22, public key matches set 00003
  read .../SETUPP.INI: Pid=55274000
B78CD-PJFDP-MPXJ6-2DPTD-FMPF3
  Windows 98 (OEM): data 0x0013f49a, hash 0x354032e, signature 0x781c50242a422, product ID 12345-000-6539014-22767
```

## Notes

- The product ID is `AAAAA-BBB-CCCCCCS-DDEEE`: `AAAAA` is the RPC (OS family constant),
  `BBB` the channel ID, `CCCCCC` the sequence, `S` the check digit, `DD` the public key
  index and `EEE` a random number.
- The builds check the key's signature with `pidgen.dll`'s short signature
  (`ported/base/ntsetup/pidgen/lib/shortsig`); the channel ID is part of the signed
  data, so a key is only valid for the set and channel it was made for.
- Keys generated here are for testing the port; they are not licensed by Microsoft.
