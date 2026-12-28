# Remote Desktop: how Windows XP does it, what the port does, what to build

Written 2026-12-28. Research only: nothing was built or run for it.

**Where each statement comes from.** *Source*: read in the XP SP1 tree (termsrv, win32k, msgina, shell) or, for the
RDP drivers XP's tree lacks, in Server 2003's. *Binary*: read by disassembly of the XP CD's x86 `winlogon.exe`
(516,608 bytes), for which there is no source; the hexadecimal numbers are addresses in that file. *Port*: read in
the port's patches. Where something is a conclusion and not a reading, it says so.

## 1. The short version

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
- If the person chosen has a session, it is connected to the console. If not, the credentials wait on the pipe
  `\\.\Pipe\TerminalServer\AutoReconnect` (open to SYSTEM only), the console is disconnected, and the winlogon of the new
  console session collects them (`WlxQueryConsoleSwitchCredentials`), so nobody types twice. Design 0 uses the same pipe
  for its transfer into session 0. In spite of its name, the pipe has nothing to do with automatic reconnect.
- A session that is disconnected and not the console **waits before it shows a logon screen** (10351f3). Without that, two
  sessions would each run a Welcome screen.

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

## 5. The port against XP

From reading the port's patches. "Effect" is a conclusion unless it says *seen*.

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

| Report | What this research says |
|---|---|
| Console at 640 by 480 after a session (Pi 4), "sets itself back to 640x480" (Pi 5) | Not proven. The route is 4.6. On a board, unlike in QEMU, the firmware can refuse a mode or give another scan line; `bcmvideo` then returns an error, and win32k falls back to 640 by 480. To prove it, the driver has to record the refusal itself. The Pi 5's firmware is already known to grant smaller sizes with the wrong scan line (GAPS.md, 2026-12-28), so there the list has one size and no 640 by 480 to fall back to: that report may be about the client's window, which has to be asked |
| "A user needs to have logged in before" (Pi 5) | Not explained. Rows 3, 5 and 10 are the candidates. TermService also starts a minute after the console's winlogon, by XP's own design, so a connection in the first minute finds no listener |
| Drop after about 90 s without input (once, on a board) | No timer of XP's fits. Look at the network driver and the line, with a capture |
| Slow on a Pi | Row 15 is one part. The rest needs measuring |
| No clock in the tray of a remote session | Not looked at here |
| Red and blue exchanged at 16 bits (rdesktop, Pi 5) | Not looked at here; an earlier note calls it a fault of that rdesktop |

## 7. What to build

One new source file of the port's own for sessions (say `tsession.c`), called from the Windows 2000 code, in place of more patches
inside `connect.c` and `sas.c`. It can be written for both ports at once. The order is by dependence and by use on a Pi.

**Stage 0. See first.** `bcmvideo` and the Pi 5's display driver record a refused mode (wanted, given, result) in the registry, as
`bcmusb` does its failures. winlogon gets a trace of session notices and decisions that can be switched on. Run section 8 once with
today's system, as the baseline.

**Stage 1. The handshake** (rows 1 to 6, 9, 16). `ReconEvent`; the whole table of 4.4 except the design 0 rows; the synchronize event
reset at the right moments; `IsActiveConsole()` beside `g_Console`, with each of the 45 uses sorted; classes 28 and 31.
*Small, and the most likely to be felt.*

**Stage 2. Who gets which session** (rows 7, 8). The search of 4.2 for design 1 replaces the hidden list of `connect.c`; the
two questions; no second session; the checks for remote logons.

**Stage 3. Switch User** (rows 10 to 12). SAS 10, the logon mutex (msgina ordinals 24 and 25), `ShellReturnToWelcome` (21), the wait
before the logon screen, the credential pipe. Win+L then goes to the Welcome screen as on XP. *The largest stage; the pipe is
security-sensitive: SYSTEM only, lengths and offsets checked, the sender's token duplicated from its process.*

**Stage 4. Single session** (row 13). Needs the pipe of stage 3. Only for domain machines and with switching turned off.

**Stage 5. The rest** (rows 14, 15, 17). Automatic reconnect, visual limits, Remote Assistance. Row 15 is independent of the others
and can be moved forward if slowness matters more.

Stages 1 and 2 belong in one card: 2 reads the locked state that 1 reports.

## 8. How to test it

Each from the client and at the console, on both ports in QEMU, then once on a board:

1. Connect with nobody logged on; close the client at the logon dialog; `qwinsta` shows no session left behind.
2. Same user at the console and remotely, both directions; the size of the console after it.
3. The same with the session locked, and with the screen saver running.
4. Another user at the console: yes, no, and no answer for 20 seconds.
5. Pull the line, connect again; the same session, no second one.
6. Connect while the console is logging on, and while it is logging off.
7. Switch User to a user with a session, and to one without; Win+L; Win+L over RDP.
8. Restart and shut down with a second session disconnected.
9. With `AllowMultipleTSSessions` 0: 2 and 4 again, as administrator and as a limited user.

## 9. Not covered

- The RDP drivers were read in Server 2003's version, which the port uses; they were not compared with the XP CD's.
- The protocol on the wire, licensing, drive and printer redirection, `rdpclip` and the client (`mstsc`) were only placed, not mapped.
- In winlogon: the security options dialog (1028102), the start of the user (10342a3), the logoff (1020acd) and suspend with remote
  sessions (10246d8, 1023efb) were not read in full. Each belongs to the stage that touches it.
- smss's side was followed only as far as Terminal Services calls it.
