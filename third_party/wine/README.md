# Files of Wine

The files here are part of [Wine](https://www.winehq.org/), release **11.0** (`VERSION`), copied from
its source archive (`https://dl.winehq.org/wine/source/11.0/wine-11.0.tar.xz`). Wine is free
software under the **GNU Lesser General Public License, version 2.1 or (at your option) any later
version**: see `LICENSE` and `COPYING.LIB`, and `AUTHORS` for who wrote it. Each file keeps its own
copyright notice. The licence of Wine covers these files and the modules built of them; it does not
change the terms of anything else in this repository.

The port uses Wine for system files that none of the Microsoft source trees has the source of. Each
is built as a library of its own, with the same exports as the original, by `build/make-winelib.sh`:

| Module | Built of | Stands in for |
| --- | --- | --- |
| `cabinet.dll` | `dlls/cabinet`, `libs/zlib` | the cabinet library |
| `jscript.dll` | `dlls/jscript` | the JScript engine |
| `vbscript.dll` | `dlls/vbscript` | the VBScript engine |
| `oleaut32.dll` | `dlls/oleaut32` | OLE Automation (no Microsoft tree has a source XP's images can use) |
| `usp10.dll` | `dlls/usp10` with `dlls/gdi32/uniscribe` | Uniscribe (no Microsoft tree has its source: 2003 has headers and a failure stub, Windows 2000 and NT 4.0 nothing). Wine has it inside gdi32; here it is a DLL of its own, as on XP (`patches/usp10-standalone.patch`) |
| `rsaenh.dll` | `dlls/rsaenh`, `libs/tomcrypt` | the RSA cryptographic provider (CryptAcquireContext of PROV_RSA_FULL; uxtheme checks the signature of a visual style through it). No Microsoft tree has one that builds: XP has `ds\win32\ntcrypto\rsaaes`, an orphan its `dirs` does not name, out of step with its own headers and without its delay-load stubs, and like NT 4.0's `ntcrypto\scp` it needs the engine library rsa32.lib, an x86 binary; Server 2003 and Windows 2000 have the headers only. advapi32 of the tree, built outside the build lab, takes a provider without the signature of Microsoft (`PROMISCUOUS_ADVAPI`, mergedcomponents\advapi32\sources). `InitializeCriticalSectionEx` is in `tools/wine/winecompat.c` |
| `msxml3.dll` | `dlls/msxml3`, `libs/xml2`, `libs/xslt` | MSXML 3.0, the XML parser, DOM, XSLT and XMLHTTP of the system (Help and Support, WMIC's formats, OOBE). No Microsoft tree has it: XP has the interface library of `enduser\stuff\msxml2` alone, Windows 2000 the source of the older msxml.dll (2.5). IE 7's URL objects (IUri), which it resolves every URL through and XP's urlmon lacks, are `tools/wine/winecompat-uri.c` |
| `msxml2.dll` | `dlls/msxml2` | MSXML 2.6: Wine's module, a forward of its classes to msxml3, which registers them |
| `dispex.dll` | `dlls/dispex` | the proxy and stub of `IDispatchEx`, which carry a call into a script from another thread or process (events of the Help Center). No Microsoft tree has its source |

libxml2 (`libs/xml2`) and libxslt (`libs/xslt`), which Wine carries and msxml3 is built of, are not Wine's
own: they are under the MIT licence of their authors, `libs/xml2/COPYING` and `libs/xslt/COPYING`, which
apply to them in place of Wine's.

## What is here

- `dlls/NAME`, `libs/NAME` — the sources of each module of `MODULES`, without its tests, and
  `dlls/winecrt0`, the start-up library every module of Wine links.
- `include/` — the headers of Wine those sources include, and only those.
- `gen/` — files that Wine's own tools generate from the sources above, kept here so that a build
  needs neither a tree of Wine nor its tools: the headers `widl` makes of the `.idl` files
  (`gen/include`), and for each module its parsers (`bison`), type libraries and registration
  resources (`gen/mod`).
- `patches/` — the changes the port makes to the files of Wine, each with its reason at its head, and
  `patches/series`, the order they are applied in. They are already applied to the copies here;
  everything else is as Wine released it. `tools/wine-check.sh` proves that against a tree of
  Wine 11.0: every patch applies without a reject, and the result is these files byte for byte.
  (Until 2026-12-31 it was not so: two patches did not apply and the changes of eight modules were in
  no patch. The seven patches that hold them now are the last of the series.)
- The modules `hlink`, `qcap`, `qdvd` and `msscript.ocx`, with `libs/strmbase` and `libs/strmiids`,
  are here since 2026-12-31. Before, they were built from the whole tree of Wine outside the
  repository, with `winecrt0` as Wine has it.

The table below does not list every module and patch: `MODULES` and `patches/series` are the lists.

## Changes to Wine

| Patch | File | Change |
| --- | --- | --- |
| `jscript-arraybuf-align.patch` | `dlls/jscript/arraybuf.c` | `DECLSPEC_ALIGN(sizeof(double))` written as `DECLSPEC_ALIGN(8)`: Microsoft C takes no `sizeof` there |
| `asm-block-end.patch` | `include/wine/asm.h` | a line continuation missing in two macros, which left a brace alone in the file for a compiler that is not GNU C |
| `rpcndr-arm-clientcall2.patch` | `include/rpcndr.h` | The proxies `widl` makes for 32-bit ARM pass the arguments themselves to `NdrClientCall2`; XP's 32-bit `rpcrt4` takes, as on x86, their address. Every call of OLE Automation from one thread or process to another (`IDispatch::Invoke`, `ITypeInfo`, `IEnumVARIANT`) failed in the 32-bit port, among them the toolbar of the Help Center (2026-12-28). |
| `winecrt0-xp-registrar.patch` | `dlls/winecrt0/register.c` | the registrar a module registers itself through (its `DllRegisterServer`, the `WINE_REGISTRY` resources) taken from XP's `atl.dll` (`DllGetClassObject`, `CLSID_Registrar`) where there is no `atl100.dll`, as on XP: before, every module of Wine failed to register (80004002) |
| `oleaut32-regtypelib-filename.patch` | `dlls/oleaut32/typelib.c` | `LoadRegTypeLib` looks for a registered type library by its file name alone when the registered path does not load, as Microsoft's does (NT 4.0 `clutil.cxx`): XP's hives register `%SystemRoot%\system32\activeds.tlb` unexpanded, and ADSI's WinNT provider (Local Users and Groups) found no type library |
| `rsaenh-genkey-persist.patch` | `dlls/rsaenh/rsaenh.c` | `CryptGenKey` of a signature or exchange key pair writes the container at once, as Microsoft's provider does; Wine writes it only when the last handle of the container is released, which a service that holds its container until the machine shuts down (inetinfo: the keys of the metabase) never does, and after a restart IIS Admin ended with NTE_BAD_SIGNATURE (a board, 2026-11-30) |
| `jscript-assign-default-member.patch`, `vbscript-assign-default-member.patch` | `dlls/jscript/engine.c`, `dlls/vbscript/vbdisp.c` | `object.property(index) = value` of a property that takes no index and returns an object is an assignment to the default member of that object, as in Microsoft's engines; the object itself refuses it (`DISP_E_BADPARAMCOUNT`), and Wine left it at that (the invitations of Remote Assistance are written so). In JScript the same of a variable, `dictionary(key) = value`, ended the program with an assertion |
| `jscript-caller-per-call.patch`, `vbscript-caller-per-call.patch` | `dlls/jscript/{jsutils.c,jscript.h,dispex.c}`, `dlls/vbscript/{vbdisp.c,vbscript.c,vbscript.h}` | Every call into a script gets a caller object of its own. Wine has one for the whole engine, so when a page calls another and that one calls back, `SID_GetCaller` leads round in a ring, and MSHTML's `GetCallerCommandTarget`, which follows it to the end, never returns (the helper's window of Remote Assistance hung after a chat message). |

What a module needs that the system here lacks (a few routines of newer C run-times and of newer
versions of Windows) is not patched into Wine but supplied beside it, in `tools/wine/winecompat.c`
and `tools/wine/winecompat.h`.

## Adding a module or moving to another release

1. `build/get-wine.sh` fetches the release named there into `src/wine` beside the NT trees, builds
   its `widl` and generates the headers.
2. Add the module to `MODULES` (and a patch to `patches/` if its sources need one).
3. `tools/wine-vendor.sh` rebuilds every module of `MODULES` from the whole tree and copies here
   what the builds read, then applies the patches.
