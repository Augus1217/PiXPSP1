# Batch 5c: COM+ (`ported/com/complus`)

Read-only review of 2026-12-30, branch `sp3-work-plus-review` at 47b9d2d7. Nothing was built, run or changed. Everything here comes from reading the source, from disassembling the CD's x86 DLLs, and from the export tables and build logs of both ports.

- **CONFIRMED**: traced in the source from cause to effect. Where the same instruction was looked up in the CD's binary, the finding says so.
- **PLAUSIBLE**: the code allows it, but the effect needs a run, or depends on what is named.
- **Inherited**: the CD's DLL does the same, and the port copied it on purpose. It is still a defect, but fixing it is a deviation from XP to be decided. **Port's own**: XP does not have it.
- **Latent**: the code is wrong, but nothing on a card reaches it today (see "What is live").
- Paths are relative to `ported/com/complus`. Line numbers are those of the applied file.
- Left out: what `GAPS.md` has (the catalog, most classes of `comsvcs`, MSDTC), and the key-building finding of batch 5a, fixed since.

## The area, by directory

162 files, 41,047 lines; 19 of the files are edit scripts (497 lines). All were read in full.

| Directory | Files | Lines | What it makes | On the cards |
|---|---|---|---|---|
| `es` | 66 | 23,909 | `es.dll`, the COM+ Event System: tier 1 (objects, collections, the firing agent, in the program's process), tier 2 (the EventSystem service), tier 3 (its store in the registry), txf's worker queue | yes, live |
| `clbcatq` | 29 | 5,940 | Libraries only: `sdtfst` (table cache and cursor) 1,681, `sdtclb` (tables of the registration database) 1,435, `stdispenser` 1,352, `sdtfxd` (fixed tables) 652, `sltshp` (shapeless table) 638, `complib`, `regdbapi`, `inc` 182 | **no `clbcatq.dll` is made** |
| `colbact` | 12 | 5,560 | `colbact.dll`: load balancing, pooling and partition activators, partition cache | yes, but nothing names its classes |
| `util` | 11 | 2,259 | `complusutil.lib`: error log and process dump, stack walk, locks | in `comsvcs`, `colbact` |
| `mfcsubs` | 13 | 949 | `mfcsubs.dll`; seven edit scripts over the VC6 MFC source | yes |
| `catinc` | 6 | 948 | Interface definitions of the catalog | headers |
| `inc` | 10 | 844 | Headers | |
| `comsvcs` | 6 | 444 | `comsvcs.dll`: entry points, registration, log | yes |
| `catsrvps` | 4 | 106 | `catsrvps.dll`: MIDL's proxies | yes |
| `comres` | 5 | 88 | `comres.dll`: the CD's resources | yes |

**What is live.** `es.dll` runs on every card: tier 2 in `svchost -k netsvcs` as LocalSystem, tier 1 in every program that fires or subscribes (SENS among them). `mfcsubs`, `comres` and `util` are used. `clbcatq` is libraries without a DLL, and no registration in the tree names the activators of `colbact`; findings there are **latent** and come alive the day the catalog is written. They are worth fixing before that, not today.

**The trust boundary of `es`.** Tier 1 runs in the caller's process, so any check made only there protects nothing: a program can talk to tier 2 directly. `svchost` starts the group with `CoInitializeSecurityParam` 1 (`ported/mergedcomponents/setupinfs/hivesft.inx:1912`), which gives COM a NULL access list, so every local user reaches tier 2. Findings 1 to 8 follow from tier 2 trusting what tier 1 is supposed to have checked. Whether a remote user reaches it was not examined.

## Part A: defects

6 high, 22 medium, 18 low.

| # | Severity | State | Port | Where | What |
|---|---|---|---|---|---|
| 1 | high | CONFIRMED, inherited | both | `es/eventclass2.cpp` 144-189, 15-43 | Any user can have the service register any DLL for any CLSID as LocalSystem |
| 2 | high | CONFIRMED, inherited | both | `es/subscription2.cpp` 168-305 | Any user can store a machine-wide subscription, with any owner |
| 3 | high | PLAUSIBLE, inherited | both | `es/subscription2.cpp` 325, `eventclass2.cpp` 196, `security2.cpp` 90-138 | The service calls an object of the client's own with its LocalSystem identity, at impersonate level |
| 4 | high | CONFIRMED, inherited | both | `es/subscription2.cpp` 205-213, 307-311 | A store that is refused deletes the subscription it was refused for |
| 5 | high | CONFIRMED, inherited | both | `es/eventsystem2.cpp` 383-424; `table.cpp` 637-664, 764-799 | One bad key name, which any user can create, stops every query of the event system, over restarts too |
| 6 | high | CONFIRMED, inherited | both | `es/agent.cpp` 1598-1611; `typeinfo.cpp` 64-67; `sectools.cpp` 242 | Strings from the store overrun stack buffers of whoever fires the event |
| 7 | medium | CONFIRMED, inherited | both | `es/row.cpp` 75-80, 250-270, 587-613; `notify.cpp` 328 | The type and length of values from the client are never checked: the service uses numbers as pointers |
| 8 | medium | CONFIRMED, inherited | both | `es/eventsystem2.cpp` 264, 302, 356, 416, 452, 845; `notify.cpp` 1061 | Enumerations from the wire index tables of two and three function pointers |
| 9 | medium | CONFIRMED, **port's own** | ARM64 | `es/machaddr.cpp:81` | The list of the machine's addresses is allocated with x86 sizes: the heap block is overrun |
| 10 | medium | CONFIRMED, inherited | both | `es/agent.cpp` 1754-1783, 1839, 2026-2031 | Parallel firing: after a timeout the worker uses the freed firing |
| 11 | medium | CONFIRMED | both | `es/agent.cpp` 2349-2379 | All firings of a method share one enumerator: concurrent firings lose or repeat deliveries |
| 12 | medium | CONFIRMED, inherited | both | `es/parser.cpp` 728-737, 1315-1403 | A short criteria string exhausts the memory or the stack of the service |
| 13 | medium | CONFIRMED | both | `es/eventsystem2.cpp` 540-585 | Any user can switch any other user's subscriptions on and off |
| 14 | medium | CONFIRMED | both | `es/eventsystem2.cpp` 639-664 | One missing row stops the activation at logon and keeps the user's hive loaded |
| 15 | medium | CONFIRMED, inherited | both | `es/service.cpp` 137-155 | The first caller after a start chooses the registry key of the machine's store |
| 16 | medium | CONFIRMED | both | `es/notify.cpp` 786-847; `eventsystem2.cpp` 217-242; `espartitionutil.cpp` 58 | A malformed change notification makes the caller wait two minutes and leaks its event |
| 17 | medium | CONFIRMED, inherited | both | `es/notify.cpp` 1039-1045 | One hung client blocks every store and removal of a subscription |
| 18 | medium | CONFIRMED | both | `es/notify.cpp` 620, 671, 1137, 1151 | A service thread that fails to start COM blocks all notifications for good |
| 19 | medium | CONFIRMED, inherited | both | `es/row.cpp` 75-80, 107-128 | Stored strings over 130 characters are read back without a terminator |
| 20 | medium | CONFIRMED, **port's own** | both | `es/enum.cpp`, `agent.cpp`, `properties.cpp`, `eventsystem2.cpp` | Six sources are compiled without unwinding: an exception that is caught leaves its lock held |
| 21 | medium | CONFIRMED | both | `es/table.cpp` 708-727, 782-789; `subscription2.cpp` 195, 268 | A row lock held over calls to the client blocks the whole table |
| 22 | medium | CONFIRMED | both | `util/svcerr.cpp` 507, 523, 548 | Finished messages are used as format strings |
| 23 | medium | CONFIRMED, **port's own** | both | `comsvcs/comsvcs.def` | The eight exports have ordinals 1 to 8; sixteen of the CD's 24 are missing |
| 24 | medium | CONFIRMED, port's own, latent | ARM64 | `clbcatq/sdtfst/sdtfst.cpp` 168-189 | Two 4-byte columns share one slot of a row; an odd number fails the table |
| 25 | medium | CONFIRMED, latent | both | `clbcatq/sdtfst/sdtfst.cpp` 373-386 | A value of more than 100,000 bytes overruns the cache |
| 26 | medium | CONFIRMED, latent | both | `colbact/lbact.cpp` 417-454 | The registry watcher spins at full load in a process of a limited user |
| 27 | medium | CONFIRMED, latent | both | `colbact/partcache.cpp` 568-587; `partds.cpp:665` | A user without a partition gets the default partition of another |
| 28 | medium | CONFIRMED, inherited, latent | both | `colbact/partcache.cpp` 190-224, 331-341 | The partition cache trusts a section and a mutex that any user can make |
| 29 | low | CONFIRMED | both | `es/agent.cpp` 295, 834, 2629, 2698, 1582, 2297 | Firing agent: error paths and unlocked state |
| 30 | low | CONFIRMED | both | `es/enum.cpp`, `properties.cpp`, `typeinfo.cpp` | Collections and enumerators: leaks, races, a lock over a call |
| 31 | low | CONFIRMED, **port's own** | ARM64 | `mfcsubs/strcore.cpp:192` | A string at some addresses is taken for a resource number: the `CString` is empty |
| 32 | low | CONFIRMED, **port's own** | ARM64 | `es/errlog.cpp` 41-46; `util/svcerr.cpp` 882-893 | Addresses in event log entries lose their upper half |
| 33 | low | CONFIRMED, inherited | both | `mfcsubs/strex.cpp` 398-404 | `CString::Format("%f")` of a large number overruns the heap |
| 34 | low | CONFIRMED | both | `es/table.cpp`, `row.cpp`, `eventsystem2.cpp`, `eventclass2.cpp` | The store: uninitialised data on failures, leaks |
| 35 | low | CONFIRMED | both | `es/security2.cpp` 54-85 | The access check says yes when the caller cannot be identified |
| 36 | low | CONFIRMED | both | `es/subscription.cpp`, `eventclass.cpp` | Tier 1: objects returned with a failure, properties sent uninitialised |
| 37 | low | CONFIRMED | both | `es/notify.cpp` 851-873, 684-783, 961-1010 | Notification thread: never idle after a failure, locks over calls |
| 38 | low | CONFIRMED | both | `es/workerqueue.cpp`, `machaddr.cpp` | Worker queue and address list: smaller faults |
| 39 | low | CONFIRMED | both | `es/dllmain.cpp` 422-466; `util/debug.cpp`; `comsvcs/comsvcs.cpp` | Work under the loader lock; `DllCanUnloadNow` forgets the proxies |
| 40 | low | CONFIRMED | both | `util/svcerr.cpp` | Event log text: missing terminators, an underflow, the wrong resource DLL |
| 41 | low | CONFIRMED | both | `util/stackwalk.cpp` | Stack walk: unlocked globals, unchecked memory |
| 42 | low | CONFIRMED, latent | both | `clbcatq/sdtfst/sdtfst.cpp` 249, 440-447, 1406-1430 | Table cache: a double free, a block lost on failure |
| 43 | low | PLAUSIBLE, latent | both | `clbcatq/sdtfst/sdtfst.cpp` 500-504, 1600 | Table blocks from the wire are used unchecked |
| 44 | low | CONFIRMED, latent | both | `clbcatq/sdtclb`, `stdispenser` | Tables of the registration database: overrun of the write arrays, leaks, a released pointer returned |
| 45 | low | CONFIRMED but for one, latent | both | `colbact/*` | Activators: read-only mapping written, division by zero, unset pointers |
| 46 | low | CONFIRMED | both | `es/mfstempl.h` 249, 287; `esmap_t.h` 343-365 | Out of memory in two containers |

### 1. Any user can register a COM class as LocalSystem

- **Where:** `CEventClassTier2::Initialize` (`es/eventclass2.cpp:144`). The only access check is inside `if (!fNew)` (163-171). For a new row nothing is checked: the client's 14 fields are written, and when the client gives a type library path, `RegisterClass(pszReserved, fields)` (181) runs with the service's identity. The row itself comes from `GetObjectByID`, which checks nothing either. The CD's `es.dll` is the same (76b91b03-76b91b98: the jump for a new row skips the check).
- **Failure:** a limited user gets the tier 2 event system, asks for an event class with a fresh key, and calls `Initialize` with an `EventClassID` of their choice, a name of their choice and the path of a DLL they own. `RegisterClass` writes `HKCR\CLSID\{id}\InprocServer32` = that DLL, its `ProgID` keys and an `AppID` with `DllSurrogate` (`comreg.cpp` 116-192, 253-297). If the CLSID is one that a privileged process creates, that process loads the user's DLL: local elevation to SYSTEM. The names become keys directly under `HKCR` too, and removing the event class (`EsUnregisterEventClass`, 46) deletes the CLSID and ProgID trees by the names stored in the row, so its owner can also delete registrations of others.
- **Fix:** in the service, not in tier 1: demand an administrator for a new event class. Independently, refuse to register over a CLSID or ProgID that exists and was not made by this event class, and refuse a name with a backslash. Event classes are normally stored by setup programs, so an administrator check should cost little; that was not verified and needs a test with COM+ setup and SENS.

### 2. Any user can store a subscription for the machine

- **Where:** `CEventSubscriptionTier2::Initialize` (`es/subscription2.cpp:168`). For a new row (`fNew`) there is no check. "Only administrators may store a subscription that is not per user" exists only in tier 1 (`subscription.cpp:1315`), and so does the rule for `OwnerSID` (`put_OwnerSID`, `subscription.cpp:755`).
- **Failure:** a limited user calls tier 2 directly and stores a subscription that is active for the whole machine, names any SID as its owner, and any `SubscriberCLSID` or moniker. Publishers that run as services create that subscriber when they fire: in their own process when the publisher allows in-process activation, otherwise with their identity as the client. With `PerUser` and another user's SID the service loads and writes that user's hive (220-222). This is also the way in for finding 6.
- **Fix:** repeat tier 1's rules in the service, on the caller's token: administrator, or `PerUser` with the caller's own SID.

### 3. The service calls the client's object as LocalSystem

- **Where:** `Initialize` of both tier 2 objects takes `IEventSystemTier2* pTier2`, meant to be the client's proxy of the service itself. It is whatever the client passes. `EsSetCloakingBlanket` (`security2.cpp:90`) sets the default impersonation level with dynamic cloaking and then calls `CoRevertToSelf` (136). The later calls `pTier2->NotifyChange2` (`subscription2.cpp:325`) and `pTier2->NotifyChange` (`eventclass2.cpp:196`) are made while not impersonating, so dynamic cloaking sends the process's token.
- **Failure:** a client passes an object of its own. It receives a call from LocalSystem. `svchost.c` 648-655 of the XP tree uses `RPC_C_IMP_LEVEL_IMPERSONATE` when the group names no level, and `netsvcs` names none. The object calls `CoImpersonateClient` and runs as SYSTEM; XP SP1 has no "impersonate a client" privilege to stop it (none in `base/ntos/se`). The transient verifier's `QueryInterface` on objects that clients registered (`notify.cpp:1165` ff., on a service thread) looks to have the same exposure.
- **State:** the calls, the order and the defaults are confirmed in the source. That the client can use the token was not tried: PLAUSIBLE.
- **Fix:** do not call the parameter. The service has the event system object: call its own `NotifyChange`. Where a client's object must be called (sinks, transient subscribers), set `RPC_C_IMP_LEVEL_IDENTIFY` first. `Advise`'s sinks use static cloaking set while impersonating the client and are right.

### 4. A refused store deletes the subscription

- **Where:** `es/subscription2.cpp`. The row exists, the caller is neither owner nor administrator: `hr = E_ACCESSDENIED; __leave;` (210). The `__finally` block does `if (FAILED(hr)) m_pRow->MarkDeleted();` (309-310). The CD's binary does the same (76b915fd-76b9160b).
- **Failure:** a limited user stores a subscription with the ID of one of the machine's. They get "access denied", and the machine's subscription is gone from the store as soon as the last reference to its row is released. This works through the ordinary interface (`IEventSystem::Store` with `PerUser` true). Any later failure (a full registry, an unknown SID) removes an existing subscription in the same way.
- **Fix:** `MarkDeleted` only when `fNew`. For an existing row, decide access before anything is changed; a failure after `Clear` should put the old values back, or at least be logged.

### 5. One key name stops the event system

- **Where:** `GetSubscription` (383) and `GetObjectByID` (402) in `es/eventsystem2.cpp` pass the client's string to `CTable::CreateRow` (`table.cpp:637`), which makes a registry key of it. `GetObjectByID` checks nothing; `GetSubscription` asks for "get" access, which everyone has. The reader, `CTableCursor::MoveNext` (764), enumerates with a buffer of 117 characters and returns every error but "no more items" (778), and `REGDB_E_ROWINCOMPLETE` for a key without the value `Active` (796). The buffer is the CD's (76b9ae11).
- **Failure:** (a) a name of 117 to 255 characters: `RegEnumKeyEx` gives `ERROR_MORE_DATA`, and every query of that table that scans it fails. (b) the name `X\Y`: the service makes the key `X` as a parent, without `Active`, and every scan that reaches it fails. From then on no subscription is found, SENS and COM+ events are dead, and a restart does not help, because the key is not volatile. A limited user needs one call.
- **Fix:** accept only the forms `EsMakePartitionedID` makes (one, two or three GUIDs with the separator) in `CreateRow`'s callers. In `MoveNext`, log and pass over a key it cannot read, as it already does for one that has vanished.

### 6. Strings from the store on the publisher's stack

- **Where:** `CFiringControl::InvokeSubscriber` (`es/agent.cpp`) builds `[session:n!]partition:{..}!new:<subscriber>` with `wcscat` in `WCHAR szMoniker[256]` (1598-1611). `<subscriber>` is `SubscriberCLSID`, a string that nothing checks: not `Initialize` of tier 2 and not `CreateFromTier2`.
- **Failure:** a `SubscriberCLSID` of more than about 190 characters overruns the stack of every process that fires a matching event. With finding 2 a limited user can store it, and the publishers include services. Without an attacker, a damaged entry crashes the publisher.
- **The same pattern:** `EsLoadTypeLibOfInterface` appends the event class's `FiringInterfaceID` to `WCHAR szKey[66]` (`typeinfo.cpp` 64-67, from `agent.cpp:2676`). `sectools.cpp:242` copies an `OwnerSID` that no account has into a buffer of 1,024 characters; its parser accepts any number of digits, so `S-1-5-000…` of thousands of characters passes. It is reached from `agent.cpp:1590` and, in the service, from `subscription2.cpp:294`.
- **Fix:** validate the GUID and SID fields in tier 2's `Initialize` (`CLSIDFromString`, `ConvertStringSidToSid`), and size or bound the three buffers.

### 7. Types and lengths from the client

- **Where:** the client sends arrays of `PROPVARIANT`. `RegDBWriteValue` chooses by the *field's* type and reads `bstrVal` for a string field whatever `vt` the client sent (`row.cpp` 75-80). `EsMakePartitionedIDFromFields` and the uses of `fields[ES_SUBF_OWNER_SID].bstrVal` do the same. `SetPropertyBag` (587-613) runs over the count of the *names* and indexes the *values* with it, without looking at the type or count of either. `WriteBagValue` copies a string of any length to the stack (258). `Fire2` uses the property `Criteria` as a string without a test (`notify.cpp:328`).
- **Failure:** a client that calls tier 2 itself sends `VT_I8` with a number in a string field: the service reads at that address and, if it is readable, stores the text in the registry, where the client reads it back. Fewer values than names: the service reads past the array. A property value of a megabyte: stack overflow in `svchost`. Access violations are caught (`ES_TRY`), but see finding 20.
- **Fix:** one validation at the head of both `Initialize` methods: each `vt` is `VT_EMPTY` or the field's type; both vectors have the expected type and the same count. Heap memory in `WriteBagValue`.

### 8. Enumerations from the wire as table indices

- **Where:** `g_rgTier2Types` has 2 entries and is indexed with the client's `ES_OBJECT_TYPE` in six places of `eventsystem2.cpp` (264, 302, 356, 416, 452, 845). `s_rgpfnNotifySink` has 3 and is indexed with the client's change type (`notify.cpp:1061`, from `NotifyChange2`, `eventsystem2.cpp:231`). The enumeration goes over the wire as 16 bits (`estier2.idl:24`), so 0 to 32,767. The CD's binary has no check in `Query` either (76b91ebc).
- **Failure:** `Query(type = 5, …)` takes a table number, a field list and later a *function pointer* (`pfnCreate`) from whatever data follows the table. At best an exception that is caught; at worst a call to an address the layout of the data section decides.
- **Fix:** `if ((ULONG)type >= ARRAYSIZE(...)) return E_INVALIDARG;` at the head of each method.

### 9. The address list on ARM64

- **Where:** `GetAddresses` (`es/machaddr.cpp:81`): `CoTaskMemAlloc(8 + cAddresses * 36)`, that is an 8-byte header, a 4-byte pointer and 16 characters an address. On ARM64 the header is 16 bytes and a pointer 8.
- **Failure:** one address needs 24 bytes and twice its length with the terminator; 44 are allocated. An address of 10 or more characters is written past the request, one of 12 or more past what the heap's rounding to 16 bytes forgives, by up to 12 bytes; two addresses of full length by 16. `192.168.1.100` is 13 characters. Heap corruption in the publisher, when a per-user subscription names a computer (`agent.cpp` 1580-1584).
- **Fix:** `sizeof(ES_MACHINE_ADDRESSES) + cAddresses * (sizeof(LPWSTR) + 16 * sizeof(WCHAR))`.

### 10. Parallel firing after a timeout

- **Where:** `CParallelFireItem` stores `m_pFiring` without a reference (`es/agent.cpp:1760`; the CD's the same, 76b7f6f0). `CParallelFiring::Finish` waits for the timeout, detaches the items that are still busy (2026-2031), and the caller releases the firing.
- **Failure:** the event class sets `FireInParallel` with a parallel firing timeout, and a subscriber is slower than it. The worker thread is still inside `m_pFiring->InvokeSubscriber` (1839), or only reaches it now, and uses the freed object, its global interface table and its method. `Detach` cancels the call and clears three pointers, but not this use.
- **Fix:** the item holds a reference to the firing (and the firing to what `InvokeSubscriber` needs of the interface and the publisher's frame), released with the item.

### 11. One enumerator for all firings of a method

- **Where:** `CMethodInfo::Fire` (`es/agent.cpp` 2349-2379) makes `m_pEnum` once a method and then does `Reset` and `Next` on it for every firing, without a lock.
- **Failure:** two threads fire the same method of one event class object, or a subscriber fires it again from inside its handler. Each `Reset` and `Next` moves the other's position: some subscribers get the event twice, others never. When the subscriptions change in between, `SetSubscriptions` can release the enumerator that is being walked.
- **Fix:** `Clone` the enumerator for each firing under `m_lock`, and `Reset` the clone.

### 12. Criteria that exhaust the service

- **Where:** `COr::Distribute` (`es/parser.cpp:728`) multiplies "(a OR b) AND (c OR d)" out. `ParseOr`, `ParseAnd`, `ParseNot`, `ParsePrimary` (1315-1403) call themselves at each parenthesis without a limit. Both run in tier 2, on a string any user passes to `Query`.
- **Failure:** *n* factors of two terms become 2ⁿ conjunctions: 25 factors, a string of under 1 KB, are 33 million. `svchost` runs out of memory and takes the other services of the group with it. Some ten thousand opening parentheses overflow the stack.
- **Fix:** a limit for the length, for the depth (say 100) and for the count of conjunctions (say 4,096); `EVENT_E_QUERYSYNTAX` beyond.

### 13. Any user can switch another's subscriptions

- **Where:** `ChangeReference` (`es/eventsystem2.cpp:540`) is what logon and logoff call with a SID. It checks no caller. For a SID it does not know, a "logoff" adds an element with the count −1 (582).
- **Failure:** a limited user calls it with another user's SID: "logon" loads that user's hive into the service and activates their subscriptions; "logoff" for a user who is logged on deactivates them. A "logoff" *before* a logon leaves −1; the real logon makes it 0, which is not "first" (564), so that user's subscriptions stay off for the session.
- **Fix:** only LocalSystem and administrators; no element for an unknown SID at logoff.

### 14. A row that is missing at logon

- **Where:** the loop of `ChangeReference` (619-689). `GetRow` in the machine's table failing (653-655) and the reads after it raise through `ES_FAIL_HR`. The releases (687-694) are ordinary statements at the end of the block.
- **Failure:** the user's store has a subscription that the machine's has not (a roaming profile, or a subscription removed by an administrator while the user was away). The exception ends the loop: all subscriptions after that one stay inactive, and `pUserDB`, the table, the enumerator and the row are never released. The hive stays open, so the profile cannot be unloaded at logoff.
- **Fix:** pass over the row (or recreate it from the user's), and release in `__finally`.

### 15. The first caller names the store

- **Where:** `CreateInstanceForUser` (`es/service.cpp:137`). The first call makes the service's one event system over the subkey `pszUser` that the caller gives; all later calls get that object "whatever they name". The CD's the same (76b90b0c).
- **Failure:** a program that calls first after the start of the service with another string points the whole machine's event system at an empty key: no subscription exists until the service is restarted.
- **Fix:** always use the machine's key and refuse any other string.

### 16. A malformed change notification

- **Where:** `NotifyChange` and `NotifyChange2` (`es/eventsystem2.cpp` 217-242) check no caller and no argument. `CNotifyThread::FireChange` (`notify.cpp:786`) splits the key and raises when a part is no GUID (805, 808), or when preparing the subscriptions fails (815, 832). `SetEvent(m_hDone)` and `delete args` stand at the end (841-846). `EsSplitPartitionedID` copies 38 characters whatever the length of the key (`espartitionutil.cpp:58`).
- **Failure:** the exception is caught further up; the event is never set. The thread that posted a removal waits the whole `ES_THREAD_IDLE_TIMEOUT` of 120 seconds in `Post` (661), and the event handle, the arguments and the strings leak. Any client can bring this about, or announce changes that did not happen; a key that is too short makes the service read past the string.
- **Fix:** `__finally` around the body of `FireChange` for the event and the arguments; validate the key in both entry points; check its length in `EsSplitPartitionedID`.

### 17. One client blocks all

- **Where:** `CNotifyManager::NotifySinks` (`es/notify.cpp` 1039-1045) calls every sink, one after the other, on the thread that stores or removes a subscription. The sinks are objects in the processes of the programs that called `Advise`; any user may.
- **Failure:** one program with a firing agent hangs (its message loop is stuck, or a debugger holds it). From then on every `Store` and `Remove` of a subscription by anybody waits for it.
- **Fix:** post to the notification thread, which has a queue already, or cancel the call after a timeout.

### 18. A service thread that never starts

- **Where:** `Post` creates the thread and waits for `m_hStarted` without limit, holding `m_lock` (`es/notify.cpp:620`). The event is set in the thread's loop (910). When `CoInitializeEx` fails (671) the thread ends without getting there. `CTransientVerifier::Verify` has the same pair (1137, 1151).
- **Failure:** `CoInitializeEx` fails once, for want of memory. `Post` waits forever with the lock, and every store after it waits for the lock.
- **Fix:** wait for the event *and* the thread handle.

### 19. Long strings from the registry

- **Where:** `RegDBWriteValue` stores a string with its byte length without the terminator (`es/row.cpp:79`). `RegDBReadValue` reads into 260 bytes; for more it takes exactly the size the registry gives (112) and passes the buffer to `SysAllocString` (128). The CD allocates the same (76b9b551).
- **Failure:** a value of 130 characters or more (a filter criteria, a type library path, a description) is not terminated in the buffer; the copy runs on into what lies behind it on the stack. Up to 129 characters, `RegQueryValueEx` adds the terminator because there is room. The over-read is confirmed; how often visible characters are appended depends on the stack and was not seen: that part is PLAUSIBLE. A filter with characters appended is a syntax error at the first firing.
- **Fix:** allocate `cb + sizeof(WCHAR)` and terminate, or `SysAllocStringLen` by `cb`.

### 20. Caught exceptions keep their locks

- **Where:** the build logs of both ports (`com_complus_es.out`) say for `subscription.cpp`, `enum.cpp`, `agent.cpp`, `properties.cpp`, `service.cpp` and `eventsystem2.cpp`: "no unwinding (__try beside objects with destructors, C2712)". `build/msvc.sh` 182-199 then compiles them without `-EHa` and `-EHsc`. `ES_TRY` swallows structured exceptions, and `ES_FAIL_HR` and `ES_CHECK_PTR` raise them. In these files the destructors in between do not run. XP's compiler unwound here.
- **Failure:** a `CLock` in the block stays locked. The sites: `enum.cpp` 327 (`get_Item`), 365, 408, 440 (`RemoveItem`, with an `ES_CHECK_PTR` under the lock), 687, 711, 739; `agent.cpp` 893. Example: `get_Item` with a bad `VARIANT` pointer returns a failure, and the next caller from another thread waits for ever. `CString` objects leak in `eventsystem2.cpp` 135 and 493 and `properties.cpp` 679.
- **Fix:** what `notify.cpp` does already: the body of the `__try` in a function of its own, so the file can be compiled with `-EHa`. Six files. The build could then count the message as an error.

### 21. A row's lock blocks the table

- **Where:** `CTable::QueryLocked` holds the table's lock for the whole evaluation (`es/table.cpp` 713), and `MoveNext` takes each row's read lock (789). `Initialize` of a subscription holds the row's write lock (`subscription2.cpp:195`) while it calls the client's object (268, `RegisterTransientObject`) and loads a hive (220).
- **Failure:** the client's object does not answer. The next query of anyone waits for that row with the table locked, and then every `CreateRow` and `GetRow` waits too. One stuck client stops the subscription table.
- **Fix:** make the calls before the lock is taken or after it is released (this falls out of the fix of finding 3).

### 22. Messages used as format strings

- **Where:** `util/svcerr.cpp`. `CError::WriteToLog` passes `m_pszMsg` as the pattern of `_vsnwprintf` (507, 523), then the finished text, which by now has paths and the program's command line in it, as the pattern of `LogData` (548).
- **Failure:** a message, a path or a program name with `%s` or `%n` in it (`ComSvcsLogError` takes the text from its caller): garbage in the entry, or an access violation in the code that reports an error, with `z_semAppendBuffers` held.
- **Fix:** `L"%s"` as the pattern in both places.

### 23. The exports of `comsvcs.dll`

- **Where:** the export tables, compared on the CD and both ports. The port has 8 names, with the ordinals 1 to 8. On the CD they are `ComSvcsLogError` 16, `DllCanUnloadNow` 18, `DllGetClassObject` 19, `DllRegisterServer` 20, `DllUnregisterServer` 21, `GetObjectContext` 22, `MiniDumpW` 25, `SafeRef` 28.
- **Failure:** an import by ordinal, or `rundll32 comsvcs.dll,#25` (`MiniDumpW` on XP), gets nothing or another function: 5 is `CosGetCallContext` on XP and `DllUnregisterServer` here. Missing by name: `CosGetCallContext` 5, two without a name (6, 7), `GetMTAThreadPoolMetrics` 8, `CoCreateActivity` 9, `CoCreateStdTrustable` 10, `CoEnterServiceDomain` 11, `CoLeaveServiceDomain` 12, `CoLoadServices` 13, `CoVerifyTrust` 14, `ComSvcsExceptionFilter` 15, `DispManGetContext` 17, `GetTrkSvrObject` 23, `MTSCreateActivity` 24, `RecycleSurrogate` 26, `RegisterComEvents` 27. A program that imports one of these does not start; one that asks with `GetProcAddress` copes (`es/workerqueue.cpp` does so for 8 and 15).
- **Fix:** the CD's ordinals in `comsvcs.def` now. The missing functions belong to the open item in `GAPS.md`; exports that return `E_NOTIMPL` would let such programs start, if that is wanted.

### 24. Rows of a table on ARM64 (latent)

- **Where:** `SetupMeta` (`clbcatq/sdtfst/sdtfst.cpp` 168-189) adds up the values in bytes, rounded to 4 (174), and divides by `sizeof(LPVOID)` for the slot.
- **Failure:** on a 64-bit machine two neighbouring 4-byte columns are at 0 and 4, both slot 0: the second overwrites the first. An odd number of them leaves a sum that 8 does not divide: `E_UNEXPECTED` (188), and the table does not open. The columns of the catalog are full of 4-byte values, so nothing of the catalog would work.
- **Fix:** round to `sizeof(LPVOID)`.

### 25. Large values in the table cache (latent)

- **Where:** `AddVarDataToWriteCache` (373-386). The growth is limited to `cbmaxVARDATAGROWTH`, 100,000 bytes, also when the value is larger.
- **Failure:** one value of 150,000 bytes: the block grows by 100,000 and `memcpy` writes the rest behind it. `(i_cb + 3) & ~3` also wraps for a size near 4 GB.
- **Fix:** at least `m_cbWriteVarData + cbPadded`; refuse a size that wraps.

### 26. The registry watcher of the load balancer (latent)

- **Where:** `CLBManager::WatchRegistry` (`colbact/lbact.cpp:417`): `for (;;)` with `RegCreateKeyExW(..., KEY_ALL_ACCESS)` under `HKEY_LOCAL_MACHINE`; the wait is inside the `if` of its success.
- **Failure:** in a process without the right to write there the call fails at once, again and again: one thread at full load for as long as the process lives.
- **Fix:** open with `KEY_NOTIFY | KEY_READ`; on a failure end the thread.

### 27. The default partition of another user (latent)

- **Where:** `CPartitionCache::AddPartition` (`colbact/partcache.cpp:568`) looks for the GUID and treats `GUID_NULL` as a free entry. `partds.cpp:665` stores the result for a user without a partition, that is `GUID_NULL`, as the user's default.
- **Failure:** `AddPartition(GUID_NULL)` finds the first free entry, "equal" to `GUID_NULL` (574), and returns its index without taking it. The next partition that is added goes there. The first user now has that partition as default, until the cache is cleared.
- **Fix:** `CACHE_NOT_FOUND` for `GUID_NULL`, and the "no partition" mark the lookups already know.

### 28. The partition cache trusts what it finds (inherited, latent)

- **Where:** `colbact/partcache.cpp`. The mutex has a NULL access list (190-202). `CreateMapping` opens an existing `Global\` section before it makes its own (331-341) and takes the counts from its header; the lookups use indices from it (643-645, 680-682) without comparing them with the counts.
- **Failure:** a limited user makes the section before `rpcss` does (XP SP1 has no privilege for global objects) with counts that are too large: `rpcss` writes outside the view. Or they hold the mutex: each lookup waits two seconds (223).
- **Fix:** check the owner of the section that exists; keep the counts from the creation and check every index; an access list for the mutex.

### 29-46, briefly

- **29, firing agent** (`es/agent.cpp`):
  - `CompareParam` 295-301 tests the address of the stack slot, not the pointer in it: a NULL by-reference argument that a filter names is read (inherited, 76b7d44a).
  - `InvokeDispatch` 834-836 clears elements that were never set when an argument cannot be converted (inherited, noted there).
  - The constructor's `break` at 2703 leaves the rest of `m_ppInterfaces` unset, and the destructor deletes it.
  - The results of `CLSIDFromString` are ignored (2629-2630).
  - `s_pMachineAddress` is made without a lock (1582).
  - After a failed `AddTail`, `Advise(NULL)`; every filter set adds a collection to `m_notifies` for the agent's life (2297-2306).
  - The firing is not released when `FireAll` fails (2381, inherited).
  - *Fix:* test the pointer, clear only what was initialised, zero the array.
- **30, collections** (`es/enum.cpp`, `properties.cpp`, `typeinfo.cpp`):
  - `get__NewEnum` leaks one reference a call (inherited, noted at 310).
  - `AddItem` with a key that is there loses the old object and still counts (422, inherited). `Add` and `ItemAdded` do not release the object when `AddItem` fails.
  - The change notification (506-534) holds the collection's lock over an RPC to the service.
  - `FirstItem` (555-568) makes its iterator before the lock and its reference after it.
  - `CEventPropertyCollection::get_Item` copies the `VARIANT` after unlocking (520-525): a `Remove` in between frees the string.
  - `CVariantEnumerator::Next` takes `celt` pointers from the stack without a limit and clears elements the caller need not have initialised (307).
  - `EsGetTypeInfoOfGuid` can raise with its lock held (24-29).
- **31, `CString` on ARM64** (`mfcsubs/strcore.cpp:192`): `HIWORD(lpsz) == NULL` looks at bits 16 to 31 only. A string in a 64 KB block whose number ends in 0000 (one in 65,536 above 4 GB) is taken for a resource number, `LoadString` finds nothing, and the string is empty. *Fix:* `IS_INTRESOURCE(lpsz)`. The line is Microsoft's; the edit script has to add it. The full MFC (`mfc42`) should be searched for the same test.
- **32, addresses** (`es/errlog.cpp` 41-46, `util/svcerr.cpp` 882-893): eight digits of the low half. The stack in every error entry of an ARM64 card cannot be resolved against a map. *Fix:* 16 digits under `_WIN64`; the buffers next to them have to grow.
- **33, `%f`** (`mfcsubs/strex.cpp` 398-404): 128 characters are counted, a `double` near its maximum needs 316. Inherited; later MFC versions compute the length. `%I64d` is not known either.
- **34, store:**
  - `GetUserHivePath` returns the result of `RegCloseKey` in place of its error (`table.cpp:106`, inherited): the caller loads a hive from an unset path.
  - `GetPropertyBag` returns `S_OK` with the full count when a value could not be read; the rest is unset (`row.cpp` 569-577).
  - `Query` leaks the remaining rows on an early return and takes its array from the stack (`eventsystem2.cpp` 285-308).
  - A failed store activates the half-written event class (`eventclass2.cpp:186`, inherited, 76b91c1b), and an owner that cannot be read skips the check (166).
  - `SetServiceDll` (`service.cpp` 726-738), `CreateKey` and `OpenKey` leak the key on a failure.
  - The map of rows compares keys by case, the registry does not.
- **35, access check** (`es/security2.cpp:65`): no token means "allowed". That is meant for calls in the process, but it holds for every failure of `CoImpersonateClient`. *Fix:* only for `RPC_E_CALL_COMPLETE`. `CloseHandle(NULL)` after it is harmless.
- **36, tier 1:** `CreateFromTier2` can fail and leave `*ppObj` set, and leaks the tier 2 objects. `PropertiesToVectors` (`subscription.cpp` 1200-1229) sends the full count when the enumeration stopped early: the service gets uninitialised pointers. `GetFromTier2ByKey` (`eventclass.cpp` 179-209) leaks a string a call.
- **37, notification thread** (`es/notify.cpp`): when the event classes could not be made, `GoIdle` raises every two minutes, is caught and logs, and the thread never ends. `GetEventClasses` (684-783) deletes a filter the control may still hold. `Advise` sets the blanket, and `Unadvise` releases a client's proxy, under the write lock.
- **38, worker queue and addresses:**
  - `WorkerLoop` puts an item back and takes it again without a pause when COM cannot be started (`workerqueue.cpp` 625-629).
  - The delayed creation holds the queue without a reference (317-331).
  - The count of starting threads is raised after the thread runs (483).
  - `m_timeout` is computed from a division that can be 0/0 (585-587).
  - `EsQueueToWorkerQueue` reports success whatever `Add` said.
  - `machaddr.cpp:166` looks the name up outside the lock; an alias over 255 characters leaves the buffer unset (55).
- **39, DLL entry:** `es` loads `wtsapi32.dll` and calls `CoGetMalloc` in `DllMain` (`dllmain.cpp` 422-440, inherited). `comsvcs` logs and cleans up its log there. A static constructor in `util/debug.cpp` reads and writes `HKLM\Software\Microsoft\COM3\Debug` at the load of every DLL that links it. `DllCanUnloadNow` (463-466) looks at `g_cObjects` and not at the proxies' count, so the DLL can go while a proxy lives (inherited, 76b81f5b).
- **40, event log text** (`util/svcerr.cpp`): `_vsnwprintf` with the full size leaves no terminator when the text is cut (478, 492, 523). `0x400 - wcslen` (531) goes below zero for a message over 1,024 characters and becomes a huge "space remaining". `SafeAppend` reads before the start of an empty string (101). Paths go into 260 characters by `wsprintfW` (578, 590, 732). `RunDll32` is started without a path. `TextFileLogger` looks for its messages in `comsvcs.dll`; they are in `COMRes.dll`.
- **41, stack walk** (`util/stackwalk.cpp` 79-91): `_StackWalk` is set before the other entry points, without a lock: a second thread that fails at the same time calls through NULL. `SymInitialize` and `SymCleanup` end the symbol session of a program that has its own. Memory is used unchecked, and nothing limits the frames before `_alloca`.
- **42, table cache** (`sdtfst.cpp`): `ContinueReadCacheLoading` lets the write cache point to the read cache (446-447); releasing the table before `PostPopulateCache` frees both. A failed reallocation overwrites the only pointer (249). `InternalSetWriteRowAction` and `InternalChangeWriteColumnStatus` (1406, 1422) write through a NULL row pointer when no row is being written.
- **43, blocks from the wire** (`sdtfst.cpp`): `InternalConsumeMarshallable` (1600) takes the blocks as they come; the offset in a row is added to the data without a test (503), and a column without the index mark is a raw pointer. It matters when a catalog server takes tables from clients: PLAUSIBLE.
- **44, `sdtclb` and `stdispenser`:**
  - `SetWriteColumn` (`simpletable.cpp` 732-755) counts up without a limit.
  - After a partial failure of `AllocWriteColumns` (658) the next call uses NULL arrays.
  - `CSimpleTable::QueryInterface` (144) leaves the pointer unset; three members are not initialised.
  - `clbdtdisp.cpp`: a table that fails to initialise leaks, and its count in `g_cAppExpTables` stays while the file name is freed (319-323).
  - `stdispenser.cpp`: `pItfPopulate` is never released (338-503).
  - `remoteutil.cpp` 161-176 releases the interface it has already returned when the last blanket fails.
- **45, `colbact`:**
  - After a mutex timeout in `CreateMapping`, `EnsureMapped` maps read-only also for LocalSystem (`partcache.cpp` 231, 425), and the next `AddSid` faults.
  - `NumSidEntries` of 0 or 65,536 in the registry becomes a division by zero (275).
  - `g_pLBManager` is visible before `Start` has set its members, and is used without a test (`lbact.cpp` 541-543, 614).
  - `QueryInterface` leaves the pointer unset in three classes (`colbact.cpp` 81-90, `lbact.cpp` 72, 561), and the callers test that pointer.
  - The pool compares process numbers without the time of creation (`poolact.cpp:362`) and starts a process under its write lock (540).
  - The length of a directory value is not checked before 16 bytes are read (`partds.cpp:233`).
  - `GetApplication` returning `S_FALSE` seems to leave a NULL that `poolact.cpp:718` uses: PLAUSIBLE, not verified.
- **46, containers:** `CArray` constructs elements in memory it did not get, because this `new` returns NULL (`mfstempl.h` 249, 287). `newAssoc` returns `E_OUTOFMEMORY` when the table cannot grow, but the element is in (`esmap_t.h` 357-363); `AddItem` then frees its key.

### Success without the work

Places where a caller is told "done" and nothing happened. Unless the last column says otherwise, the CD's DLL does the same and the port says so in a comment.

| Where | Returns | What the caller then believes | XP |
|---|---|---|---|
| `comsvcs` `DllRegisterServer` | `S_OK` | that the classes of COM+ Services are registered; only the event source and the type library are | **registers them** (`GAPS.md`) |
| `comsvcs` `DllGetClassObject` | `CLASS_E_CLASSNOTAVAILABLE` | an honest failure; listed because every class of the type library fails here | **has them** (`GAPS.md`) |
| `comsvcs` `DllUnregisterServer` | `S_OK` | that it is unregistered | same |
| `colbact/colbact.cpp:253` `UnregisterClass` | `S_OK` | that the class is gone; it deletes a key without `CLSID\`, which does not exist | same |
| `es/eventclass.cpp:743` `put_EventClassApplicationID`, and the subscription's | `S_OK` | that the application is set | same |
| `es/eventclass.cpp:869` `put_ParallelFiringTimeout` | `S_OK` | that the timeout is stored; it is set to 0 | same |
| `es/publisher.cpp`, every `put_` | `S_FALSE` | with `SUCCEEDED`, that the publisher was changed | same |
| `es/properties.cpp:331` `CVariantEnumerator::Clone` | always `E_OUTOFMEMORY`, with the clone in `*ppEnum` | the reverse case: it fails, and an object leaks | same |
| `es` `EsQueueToWorkerQueue`, `QueueToWorkPool` | success | that the subscriber will be called in parallel; the firing waits for it until the timeout | same |
| `clbcatq/sdtfxd/sdtfxd.cpp:297` `CloneCursor` | `S_OK` with a NULL cursor | a cursor: the caller uses NULL | same |
| `clbcatq/sltshp/sltshp.cpp` 39, 203, 210, 223 | `S_OK` whatever the cache said | that the table is filled, or its changes dropped | same |

### Seen, not counted as findings

- `RegisterEventSource` (`comsvcs.cpp:120`) writes `TypeSupported`; NT's value is `TypesSupported`. The misspelling is in the CD's DLL.
- `MiniDumpW` does not test the file handle for `INVALID_HANDLE_VALUE`; the dump then fails by itself.
- `EsGetEventMessageFile` and the `Debug` test (`errlog.cpp` 285, 546) open their keys for all access: for a limited user the message text and the debug switch are silently missing.
- `LCEControlServer` with 0x20 deletes the class factory without revoking it (`service.cpp:258`, noted there).
- `AllocBuffer` of `mfcsubs` leaves the shared empty string when memory runs out, and the callers copy into it: known from batch 5a.
- `CEnumUnknownTier2::Next` reports more elements than it fetched at the end; the rest are NULL.
- `cbWriteRow` in `sdtfst.cpp` adds a `DWORD` where `AddRow` adds a pointer: it counts only.
- `ES_FAILFAST` raises an exception; it does not end the process, whatever its name.

### Read closely and found right

- **Exports**, compared on the CD, ARM and ARM64: `es` (10, ordinals 6 to 15), `colbact` (7), `catsrvps` (5), `comres` (1) are identical in name and ordinal. `mfcsubs` has all 166 ordinals; its names are C++ names and differ by machine as they must.
- **Locks:** the state transitions of `util/utsem.cpp` and `es/utsem.cpp`, `CSemExclusive`, the last-reference protocol of `safegmap`.
- **Interface tables of `es`:** `QueryInterface` identity of the event class, the subscription, the event system, the publisher, the collections, the properties and the class factories; the references of `MakeEventClassObjectFactory` and its test for LocalSystem.
- **Store:** reference counts of `CRow`, `CTable` and `CRegDB`, the removal of a row from the map, the security descriptor of the store (SYSTEM and Administrators only), `AddToSvchostGroup` (it corrects a bug of the CD's DLL and says so).
- **Buffers:** the sizes at all callers of `EsMakePartitionedID`, `GetSubscriptions`' sums, the criteria of `PrepareSubscriptions`, SID to string, the 48-character keys of `comreg.cpp`.
- **Parser:** the lexer's bounds, the operator tables, the building of the plan (apart from finding 12).
- **Memory on ARM64:** the 8-byte alignment of `CPool`, the 16-byte header of `CPlex`, the references of `CString`.
- **Tables:** the wiring lookups, `MapColumnToVersion1`, the registration of the dispensers; the fixed tables' cells on a little-endian machine.
- **`colbact`:** the layout arithmetic of the partition cache, the hint and list handling of the pool, `CUserToken`, the references of the partition activator.
- **`mfcsubs`:** the edit scripts for `array_s`, `map_sp`, `plex`, `elements.h`; `mfcsubs.cpp`.

## Part B: portability

### Conditionals and code per machine

| Where | What it assumes | For riscv64, MIPS, Alpha, PowerPC |
|---|---|---|
| `util/stackwalk.cpp` 227-244 | a branch each for x86, ARM, ARM64: the machine type and three registers; `#error` otherwise | a branch; the build finds it |
| `util/stackwalk.cpp:275`, `inc/stackwalk.h:20` | 0xffffffff as "no address"; `StackWalk64` by `_WIN64` | the sentinel is wrong on every 64-bit machine; the rest carries over |
| `util/iskdpresent.cpp:11` | user shared data at 0x7ffe0000 | right for a 32-bit NT and for ARM64 as ported; use `USER_SHARED_DATA` |
| `es/agent.cpp` `CompareParam`, `GetParam` | the argument at `stackOffset` in the frame that txf's interceptor built | follows the call frame of the port (`ole32/com/txf/callframe/<arch>`); nothing here to write, but it has to be the x86-like layout |
| `util` `YieldProcessor` | nothing on ARM | the machine's pause |
| `mfcsubs/mfcsubs.def` | names with the decoration of the compiler for ARM (`PA`) and ARM64 (`PEA`) | 32-bit ports take the first form, 64-bit ones the second; `__thiscall` and `__cdecl` letters follow the compiler |
| `mfcsubs/strex.cpp` | `va_list` can be copied by assignment; `DOUBLE_ARG` by `_X86_` | a `va_list` that is an array (some PowerPC and Alpha conventions) needs `va_copy` |
| `es/workerqueue.cpp` 585-587 | a NaN converted to `LONG`: 0x80000000 on x86, 0 on ARM | RISC-V gives 0x7fffffff; test the divisor instead of relying on any of them |

### Memory order

XP's code relied on x86. These places are weakly ordered on ARM already and would be on RISC-V, Alpha and PowerPC:

- `es/workerqueue.cpp:744` releases a spin lock with a plain store. `volatile` gives no order here (`-volatile:ms` is given to `base/ntos` only). It should be `InterlockedExchange`.
- Globals tested without a lock and published by a plain store: `g_pLBManager`, `g_pfnGetRPCSSInfo`, `CMethodInfo::m_pEnum`, `s_pMachineAddress`, `CMachineAddress::m_fInitialized`, the entry points of `stackwalk.cpp`. On Alpha the *reader* needs a barrier as well.
- `utsem.cpp` relies on `InterlockedCompareExchange` as a full barrier; the port of the intrinsic has to give one.

### Pointer size

- Findings 9, 24, 31 and 32 are the four places where x86 sizes survived on ARM64. All four would be on riscv64 and Alpha. The reading, and a search for `* 36` and `HIWORD(`, found no others in this directory.
- The rows of `sdtfst` are in units of `LPVOID` and go over the wire so, and `STQueryCell` arrays go as bytes with their pointers. A 32-bit and a 64-bit machine cannot share a catalog this way; `f64BitQueryCells` is always FALSE and `Initialize64BitQueryCellSupport` is never called.
- The partition cache's section uses fixed sizes and is the same for 32 and 64 bits.

### Byte order

Little-endian throughout. A big-endian port would meet:

- the resources of `comres`, `comsvcs` and `es` (messages, type libraries) taken from the CD's x86 images;
- 4-byte cells kept in pointer-sized cells and read through `ULONG*` (`sdtfxd`, `sltshp`): the wrong half on a big-endian 64-bit machine;
- `CompareParam` reading narrow types at the start of a stack slot: the same;
- registry values of type `REG_BINARY` (`row.cpp`: 8-byte numbers, `DECIMAL`, property bags with a `DWORD` type in front) and `CPartitionProperty`'s stream: native order, consistent within one machine only.

### Alignment

- `*(DWORD*)pData` in the property bags is on memory from `_alloca` and right; the values behind that `DWORD` are copied with `memcpy`, as they must be.
- `GetUserToken` keeps a `TOKEN_USER` in a `BYTE` array of 0x80 on the stack: it needs the alignment of a pointer, which nothing promises. A `union` with a pointer settles it for MIPS and Alpha, where a misaligned access traps.
- Strings laid out by hand as `BSTR` (a 4-byte length in front: `agent.cpp` 2199-2203, 2273, `notify.cpp`'s `s_bstrCriteria`) are only 4-byte aligned. That is enough for reading them; they must not reach `SysFreeString`, and do not.

### Compiler

- Finding 20 is the general case: a file that mixes `__try` with destructors loses unwinding under today's compiler. A port to a compiler without structured exceptions needs another scheme for the whole of `es`, which reports every error by `RaiseException` and catches access violations as a matter of course.

## What was read

**In full, line by line:** all 162 files: `clbcatq`, `colbact`, `comsvcs`, `catsrvps`, `comres`, `util`, `inc`, `catinc`, `mfcsubs` (the edit scripts with the applied files around them) and `es` (tier 1, 2 and 3, the agent, the parser, the notifications, the worker queue, the containers, the definition and resource files).

**In the CD's binaries, to tell an inherited fault from one of the port:** `es.dll` at the addresses the findings name (4, 5, 8, 10, 15, 19, 29 and the missing check of 1), the export tables of six DLLs, one string of `comsvcs.dll`. Where a finding says "inherited" without an address, it rests on a comment in the port's source or on the shape of the code around it, not on a look at the binary. A finding that says neither was not compared.

**Outside the directory, only what a finding needed:** `svchost.c` and its hive entry, `build/msvc.sh` 182-199, the two build logs of `com_complus_es`.

**Not done:**

- The interface definitions of `catinc` were read, but not compared again with the CD's proxies; a comment there says they give the same bytes.
- The decorated names of `mfcsubs.def` were compared by ordinal and count, not one by one.
- The port's code was not compared with the binary function by function; a slip in copying that looks sensible would not have been found.
- No callers of these DLLs (SENS, setup, `ole32`) were read, except to see whether a finding can be reached.

**Could not be judged without running:** whether a client can use the token in finding 3; how the garbage of finding 19 looks; what lies behind the tables in finding 8; whether any program on the CD imports a missing or renumbered export of `comsvcs.dll`; whether COM+ setup and SENS still work with the checks proposed for 1 and 2.

**Order suggested for the fixes:** 4, 5, 8, 9, 22, 23, 31 and 32 are a few lines each. 1, 2, 3, 6, 7 and 13 are one piece of work: a validation layer at the entry of tier 2. 20 is mechanical. The latent ones belong to the day the catalog is written, 24 first.
