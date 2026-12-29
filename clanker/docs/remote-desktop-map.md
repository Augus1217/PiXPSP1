# Remote Desktop: how Windows XP does it, and what the port does

The research was written 2026-12-28 before anything was built. The work it asked for was done on 2026-12-28 and 29 on both
ports: section 7 says what exists, section 8 what was tested. Sections 1 and 5 describe the port **as it was before**.

**Where each statement comes from.** *Source*: read in the XP SP1 tree (termsrv, win32k, msgina, shell) or, for the
RDP drivers XP's tree lacks, in Server 2003's. *Binary*: read by disassembly of the XP CD's x86 `winlogon.exe`
(516,608 bytes), for which there is no source; the hexadecimal numbers are addresses in that file. *Port*: read in
the port's patches. Where something is a conclusion and not a reading, it says so.

## 1. The short version (before the work)

1. Terminal Services, csrss, win32k and msgina of the port are XP's own source. The quirks come mostly from
   **winlogon**, which is Windows 2000's with some of XP's behaviour written in. XP moved a large part of Remote
   Desktop and all of Fast User Switching into winlogon, and most of that is absent.
2. XP Professional has **two different designs**, chosen by one registry value. The port has a mixture of neither.
3. Reconnecting is a **handshake** between Terminal Services and winlogon. Terminal Services does its half and waits;
   the port's winlogon does not answer, so the wait passes at once and the display is switched whatever winlogon is doing.
4. The work is one new module for winlogon in five stages (section 7). The first is small and is where most of the
   "quirky" behaviour should go away.

## 2. Who does what

| Part | Its job |
|---|---|
| `termdd.sys` | the stack of a connection: channels, keyboard and mouse of a remote session, keep-alive |
| `tdtcp.sys` | the TCP connection (port 3389) |
| `rdpwd.sys` | the RDP protocol: encryption, drawing orders, compression, virtual channels |
| `rdpdd.dll` | the display driver of a remote session |
| `tsddd.dll` | the display driver of a *disconnected* session: a dummy, always 640 by 480 |
| `rdpwsx.dll` | the user-mode part of the protocol, loaded by Terminal Services: connection set-up, client data, licences |
| `termsrv.dll` | owns the sessions: listener, idle sessions, connect, disconnect, reconnect, reset, policy |
| `smss.exe`, `csrss.exe` | start a session; csrss carries out the display switch for Terminal Services through win32k |
| `winlogon.exe` | decides *which session a user gets*, asks the users, locks and unlocks, ends sessions |
| `msgina.dll`, `logonui.exe` | the logon dialog, the Welcome screen, Switch User |
| `wlnotify.dll` | started by winlogon's notifications: `rdpclip`, printers and drives of the client |

"The console" is not session 0. It is whichever session is on the monitor at the moment, and win32k publishes its number
(`ActiveConsoleId` in the shared user data; −1 while a switch is going on). XP's winlogon asks for that number almost
everywhere. Windows 2000's asks "am I session 0", which was the same thing then.

## 3. The two designs of XP Professional

`AllowMultipleTSSessions` under the Winlogon key decides. Setup writes 0 for Professional (`tsoc.inx`). When `shgina.dll` is
registered, a machine in a workgroup with more than 64 MB is changed to 1, together with the Welcome screen. The port has
that change for ARM as well, so **a normal Pi runs with 1**. Joining a domain sets it to 0.

| | 1: Fast User Switching (a normal Pi) | 0: single session (domain, or switching turned off) |
|---|---|---|
| Sessions | several, **one of them active** | only session 0 is ever used |
| A user logs on remotely | gets a session of their own, or the one they already have | the logon is *transferred* into session 0 |
| Someone else is active | is asked, then disconnected; their programs go on | an administrator may end their session; others are refused |
| At the machine afterwards | the Welcome screen, in a new console session | the classic logon dialog |
| Sessions a user can have | one, always | one, always |

XP does not report itself as "Terminal Server" through `GetVersionEx` on a workstation, so every branch of winlogon for real
servers is off. That matters when reading the binary: a good part of the code is not for us.

## 4. What happens, step by step

### 4.1 A new connection (source, binary)

1. The listener accepts; Terminal Services gives the connection to an idle session made beforehand. That session's winlogon has
   been waiting in `_WinStationWaitForConnect`.
2. winlogon first tries the client's **automatic reconnect** cookie (`WinStationAutoReconnect`). If it succeeds, the client is
   back in its old session and this winlogon ends.
3. msgina shows the *classic* dialog (the Welcome screen is only for the console and session 0) or takes the name and password
   the client sent.
4. After the logon is authenticated, and before a desktop exists, winlogon decides on the session (4.2).
5. Only if this session stays does winlogon tell Terminal Services of the logon, and the desktop starts.

### 4.2 Which session (binary: 102d19b, 101f06f, 101bd37, 101e7ea, 101d1e6)

*Checks for a remote session*: logon allowed for this user, encryption level, not a connection from the machine to itself.

*Design 1.* winlogon goes through the sessions that are active:
- the same user, or a session that is locked, or we are at the console: it is disconnected without a question;
- another user: the newcomer is asked whether to go on, then the active user is asked and has **20 seconds**; no answer is
  yes. A refusal ends the attempt with a message.

Then, if the user has a disconnected session, the connection moves into it and the new session's winlogon ends. If that fails, the
logon fails too: XP does not give a user a second session.

*Design 0.* The target is always session 0. One transfer at a time (`Global\SingleSesMutex`). An administrator is warned that the
other user's work is lost; other users are told who is logged on.

### 4.3 The hand-over (source: `WinStationConnectWorker`, `WinStationDoReconnect`)

This is the part to get right. Terminal Services, in this order:

1. Refuses unless winlogon of session 0 has said that its logon or logoff is finished (`Local\WinlogonTSSynchronizeEvent`).
2. Disconnects the session that has the client now, and the wanted session if it is on the monitor.
3. Tells the wanted session: *prepare* (only session 0 with nobody logged on), then *a switch of the desktop is coming*. Both are
   sent and waited for, up to 60 seconds.
4. Attaches the client's stack.
5. **Waits up to 45 seconds for `ReconEvent`**, by which winlogon says that its desktop is in order.
6. Has csrss and win32k switch the display.
7. Tells the session *reconnected*.
8. Makes a new session for the console if none is left there.

### 4.4 winlogon's side (binary: window procedure 1025c34)

| Notice | What XP does |
|---|---|
| Disconnected | saves the screen saver's time and stops it; ends a running screen saver; if locked, leaves the lock dialog; in both cases **resets `ReconEvent`** until the desktop has been switched; if nobody is logged on and it is not session 0, **ends the session**; tells msgina and the notify packages |
| Reconnected | **unlocks** (the user has just proved who they are); restores the screen saver; renews `WINSTATIONNAME`; at the console applies the user's power scheme; tells the theme service, msgina, smart card code and notify packages |
| Prepare to reconnect | design 0: closes the logon dialog of session 0 so that it can take the transferred logon |
| Desktop switch coming | hangs up RAS connections that belong to somebody else; sets the visual limits for the new connection |
| Session logoff | logs off; a session other than 0 with no user ends |
| Lock workstation | design 1 at the console: goes to the Welcome screen; otherwise the lock dialog |
| Screen saver off/on | while somebody shadows the session |
| Help assistant start/finish, pipe | Remote Assistance's visual limits; frees the credential pipe |

It also reports back: locked or not (class 28, which 4.2 reads) and whether automatic reconnect is allowed (class 31, off while
locked, so that a stolen cookie does not open a locked session).

### 4.5 Switch User and handing a logon to another session (source: `shell/ext/gina`; binary: 102c5f2, 102ca6c)

- Switch User and Win+L make msgina post SAS type 10. winlogon releases the logon mutex, shows the Welcome screen through
  `ShellReturnToWelcome`, and acts on its answer. Over RDP the same call *disconnects* the client.
- If the person chosen has a session, it is connected to the console. If not, msgina itself keeps the name and password, the
  console is disconnected, and the winlogon of the new console session collects them
  (`WlxQueryConsoleSwitchCredentials`), so nobody types twice. winlogon has no part in that.
- The pipe `\\.\Pipe\TerminalServer\AutoReconnect` (open to SYSTEM only) is for **design 0 alone**: the transfer of a
  remote logon into session 0. In spite of its name it has nothing to do with automatic reconnect. (The first version of
  this document had Switch User use it as well; the source of msgina says otherwise.)
- A session that is disconnected and not the console **waits before it shows a logon screen** (10351f3). Without that, two
  sessions would each run a Welcome screen.

- The thread a SAS comes from and the thread that acts on it both switch to winlogon's desktop. In the port the second one
  regularly found that desktop already there and remembered it as the user's: the session came back with a wallpaper and
  nothing else. `SetActiveDesktop` now never remembers winlogon's own desktop. XP has no such guard.
- Hot keys of XP's winlogon (binary 1023e34): Win+L (id 5) sends the same notice as `LockWorkStation`, except in
  design 1 while a DirectDraw program has the whole screen. Win+U (id 6) starts `utilman.exe /debug`, also at the logon
  screen. Windows 2000's has neither.

### 4.6 The display (source: `ntuser/kernel/misc.c`, `gre/drvsup.cxx`)

- Leaving the monitor: the disconnect desktop, then the 640 by 480 dummy driver, then the real display driver is closed.
- Remote to remote with the same protocol: the driver is told of the new client. The size stays that of the client data.
- Coming back to the monitor: the display driver is opened again and win32k asks for **the mode in the registry**.
- win32k arrives at 640 by 480 there if (a) the registry says so, (b) the registry's settings are not whole or cannot be read, or
  (c) the driver *refuses* the registry's mode: the second try is with the empty default, which means 640 by 480.
  XP writes none of these to the event log (the messages are commented out in the source).

### 4.7 Defaults worth knowing (source: `tsoc.inx`, `registry.c`)

No limit on idle, connected or disconnected time. Keep-alive is **off**, and when on is counted in minutes. Output is held back
up to 100 ms, 50 ms while the user is typing. TCP is set not to delay. Encryption level 2. So **nothing in XP's
defaults explains a drop after 90 seconds**, and slowness is not a wrong setting.

## 5. The port against XP, before the work

All seventeen rows are done. From reading the port's patches at the time. "Effect" is a conclusion unless it says *seen*.

| # | XP | The port | Effect |
|---|---|---|---|
| 1 | `ReconEvent` reset and set around desktop changes | not used | the display may be switched in the middle of a lock or screen saver |
| 2 | reconnecting unlocks | does not | a locked session asks for the password again after it was just given |
| 3 | nobody logged on and disconnected: the session ends | does not | abandoned logon dialogs may stay behind |
| 4 | screen saver stopped while disconnected | not done | it can start in a session nobody sees |
| 5 | `WinlogonTSSynchronizeEvent` reset during logon and logoff | created set, never reset | a hand-over during a console logon is not refused |
| 6 | locked state and automatic reconnect reported | not reported | locked sessions are treated as in use |
| 7 | asks the newcomer and the active user | asks nobody; another user's session is left active | two active users, which XP Professional never has |
| 8 | one session a user, or the logon fails | a failed connect falls through to a second session | duplicate sessions |
| 9 | "am I the console" from `ActiveConsoleId` | "am I session 0", some 45 places | wrong for session 0 taken over remotely and for a console session that is not 0 |
| 10 | a disconnected session waits before its logon screen | does not | several Welcome screens at once |
| 11 | Switch User (SAS 10) | not known to winlogon | Switch User does nothing; msgina's thread then waits for good, so later clicks do nothing either |
| 12 | credentials handed on through the pipe | always answers "none" | the password is typed again after a switch |
| 13 | design 0: transfer into session 0 | absent | domain machines, or switching turned off, do not work as XP |
| 14 | automatic reconnect after a broken line | absent | the client logs on again |
| 15 | visual limits by connection speed (`Remote\N` keys) | absent | full themes and effects on slow lines; one part of "slow" |
| 16 | msgina told of reconnect and disconnect | not told | its dialogs do not follow the session |
| 17 | visual limits and notices for Remote Assistance | absent | Remote Assistance |

Already right, and not to be redone: the suite mask, the signed stack modules, session space per process, the start of
TermService, the deferred logon notice, the client's credentials, the Reconnect and Disconnect notify packages, the logoff notice
before shutdown, and the hand-over of the same user's console session (*seen* in QEMU, 2026-11-25).

## 6. The reported faults

| Report | State |
|---|---|
| Console at 640 by 480 after a session (Pi 4), "sets itself back to 640x480" (Pi 5) | Open, only a board can show it. The route is 4.6: win32k falls back to 640 by 480 when the driver refuses the registry's mode. `bcmvideo` now writes the last mode it was asked for and its answer to the registry |
| "A user needs to have logged in before" (Pi 5) | Rows 3, 5 and 10 are done. TermService starts a minute after the console's winlogon, by XP's own design: a connection before that finds no listener, and in the first 25 seconds of the listener connections were seen to be reset |
| Drop after about 90 s without input (once, on a board) | Open. No timer of XP's fits. Look at the network driver and the line, with a capture |
| Slow on a Pi | Row 15 is done: a client on a slow line gets no wallpaper, themes or effects. Not measured on a board |
| No clock in the tray of a remote session | The clock is there in every test in QEMU |
| Red and blue exchanged (rdesktop) | That rdesktop: it does so at 16 and 24 bits against both ports; XP's own client shows the right colours |

## 7. What was built

| Part | Where |
|---|---|
| Sessions: the handshake, whose session, Switch User, single session, automatic reconnect, visual limits | `ds/security/gina/winlogon/tsession.c`, called from the Windows 2000 code |
| Win+L, Win+U | `sas.c`, `access.c` |
| Visual limits | XP's own `termsrv/rdfilter`, linked into winlogon |
| Remote Assistance | XP's own `sessmgr`, `rdshost`, Help Center. Faults were in the port's RPC and in Wine's script engines: [`ARCH-CASES.md`](../../ARCH-CASES.md), "RPC" |
| Terminal Services Configuration (`tscc.msc`), Remote Desktops (`tsmmc.msc`), Terminal Services Manager (`tsadmin.exe`) | Server 2003's, in Administrative Tools. XP's own `cfgbkend.dll` stays |

To see what winlogon decides: `SessionTrace` = 1 (DWORD, Winlogon key), read when a winlogon starts; it writes
`%SystemRoot%\Debug\session<N>.log`, without names or passwords.

`tscc.msc` shows settings XP Professional does not act on, such as more than one active session. "Add new connection" in
Remote Desktops is only in the right-click menu, as in Server 2003, and the server name takes no port.

## 8. What was tested (QEMU, both ports unless it says otherwise)

| Case | Result |
|---|---|
| Nobody logged on, client closed at the logon dialog | no session left behind (ARM64) |
| Same user, console and remote, both directions | passes; from a locked session on ARM64 |
| Another user at the console: yes, no, no answer (30 s, counts as yes) | passes; "no" on ARM64 |
| Line cut, client reconnects by itself (XP's `mstsc`) | passes (ARM64 as the server) |
| Switch User, Win+L, to a user with and without a session; the first user then comes back remotely | passes |
| Design 0, classic dialog: takeover, "This computer is in use", back at the console | passes |
| Slow-line client | passes (ARM64) |
| Remote Assistance: invitation, view, chat, keyboard and mouse, Esc, end | passes (helper 32-bit, asked for on ARM64) |
| The three panels | open and list the connection, sessions and users; Remote Desktops connects |
| F1 in the panels | opens their help (from the Server 2003 CD, `build/make-ws03help.sh`), on both ports. It ended Terminal Services Manager until `hhctrl.ocx` imported shell32 outright, as XP's does |

Not tested: a real domain; a board; connecting during a logon or logoff at the console; a screen saver with password, then a
reconnect; an invitation made on the 32-bit port, file transfer and voice in Remote Assistance; changing a setting in
the panels, and their shortcuts, which only a full installation makes.

## 9. Not covered

- The RDP drivers were read in Server 2003's version, which the port uses; they were not compared with the XP CD's.
- The protocol on the wire, licensing, drive and printer redirection, `rdpclip` and the client (`mstsc`) were only placed, not mapped.
- In winlogon: the security options dialog (1028102), the start of the user (10342a3), the logoff (1020acd) and suspend with remote
  sessions (10246d8, 1023efb) were not read in full. Each belongs to the stage that touches it.
- smss's side was followed only as far as Terminal Services calls it.
