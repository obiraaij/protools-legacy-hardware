# Pro Tools Legacy Hardware

Makes the legacy control surfaces that Pro Tools only supports under Rosetta (ICON D-Control and
D-Command, C|24 and the like) work with the native Apple Silicon build of Pro Tools.

Pro Tools on Apple Silicon still ships the complete native drivers for this hardware, but switches them
off whenever it detects it is not running under Rosetta. This is a small library (about 60 lines of C)
that gets loaded into Pro Tools at launch and answers "yes, this is Rosetta" to that one question, and
only when the question comes from the control-surface code. The audio engine and everything else still
get the truth.

Pro Tools itself is not changed: no patch, no new signature, and the copy protection (PACE/iLok) is not
touched. You need your own licensed Pro Tools.

I have a D-Control and Apple is phasing Rosetta out, which would have turned the desk into furniture.
With this it runs native: Pro Tools, the driver and the socket helper are all arm64, so Rosetta going
away does not affect it.

## Clone and run

Needs an Apple Silicon Mac, Pro Tools in `/Applications` and the Xcode command line tools
(`xcode-select --install`).

```bash
git clone https://github.com/obiraaij/protools-legacy-hardware.git
cd protools-legacy-hardware
./make_app.sh
```

That builds `/Applications/Pro Tools Legacy Hardware.app`. Start Pro Tools with that from now on, then
enable your controller under Setup > Peripherals like you always did.

Starting Pro Tools the normal way (Dock, Finder, double-clicking a session) gives you Pro Tools without
the shim, so without your hardware. Nothing is installed into Pro Tools.app, so uninstalling is deleting
the starter app.

`./start.sh` does the same from the command line without building an app.

## What works

The check that this gets around sits in the generic controller code of Pro Tools (the controller
manager, the Peripherals dialog and the Ethernet transport), not in the driver of one model. So it
should cover everything Avid lists as Rosetta-only in "ICON, C|24 and Command|8 Support for Pro Tools
2022.12 Onwards". I only own one of them, so this is what I can vouch for:

| | |
|---|---|
| D-Control (Main + 2 Faders), Pro Tools Ultimate 26.11.0.267, macOS 26.5 and 26.6 | works, all three units found and the desk fully usable, also in long sessions |
| XMON | works |
| D-Command, C\|24, Command\|8, anything else | not tested, I don't have one. The D-Command driver is still in the app next to the D-Control one |
| Firmware download to the units | not tested |
| Pro Tools Studio | does not work yet, see below |

If you try it on other hardware, tell me how it went (open an issue), working or not. I'll add it to
the table. If it doesn't work out of the box, [Checking your own hardware](#checking-your-own-hardware)
shows in a few minutes whether there is another check in the way.

## How it works

Pro Tools asks macOS whether it runs under Rosetta with `sysctlbyname("sysctl.proc_translated")`
(`Sys_Utils::IsRunningMacOSRosetta` and `IsRunningNativeAppleSilicon` in `CFnd.framework`). The
control-surface code asks in six places and disables the legacy controllers when the answer is "native":

1. `THWCMgr::RestoreControllers`, restoring the saved controllers at startup
2. `THWCMgr::GetConnectedHWCFamily`
3. `TPeripheralsDialog::GetNumPeripheralDialogSubViews`, the Peripherals dialog
4. `TPeripheralsDialog::DoPostCreate`
5. `TPeripheralsDialog::IPeripheralsDialog` (and `DoEvent` when switching tabs)
6. `TEtherman::Init`, starting the Ethernet transport

The same question is asked by code that has nothing to do with controllers: the audio engine (for its
thread count), analytics, the crash reporter, Qt and the Rosetta warning on the splash screen. So lying
to all of Pro Tools was not an option.

`rosetta_shim.dylib` replaces `sysctlbyname` inside the Pro Tools process through dyld interposing. On
a `sysctl.proc_translated` query it looks at the call stack. If a function with `THWCMgr`,
`PeripheralsDialog` or `Ether` in its name is on it, the answer is "yes, Rosetta". Otherwise the query
goes to the system unchanged.

It is loaded with `DYLD_INSERT_LIBRARIES`. That works because Avid signs Pro Tools with the entitlements
`com.apple.security.cs.allow-dyld-environment-variables` and `com.apple.security.cs.disable-library-validation`.

The drivers are all still there in the arm64 half of Pro Tools 26.11, checked with `lipo`, `nm` and
`strings`:

| Part | Where | What |
|---|---|---|
| `D-Control.bundle`, `D-Command.bundle` | `Frameworks/Controllers/` | the "personality", the logic of the desk |
| `HWC.framework` | `Frameworks/` | generic control surface layer |
| `TEtherman`, `TEtherUnit`, `EtherTrans`, `EthernetMacOS` | `ProTools_*.framework` | units on the network, protocol, raw Ethernet frames |
| `com.avid.bsd.shoetoolv120` | `/Library/PrivilegedHelperTools/` | helper that hands out the raw socket (PF_NDRV), universal binary |

I found the six places by logging, not by disassembling: I first ran the shim in a mode where it only
writes down who asks and always tells the truth. The code in `ProTools_*.framework` is encrypted on disk
by PACE and I deliberately left that alone. The symbol names are exported though, so they show up in a
call stack.

In the run with my desk connected the shim answered "Rosetta" 32 times to controller code and told the
truth 21 times to the rest. From the Pro Tools log of that run:

```
Architecture: Apple Silicon, native
Rosetta translation NOT running
ShoeTool_GetPFNDRVSocket - received successful reply, socket=196
Progress: Scanning for Legacy Ethernet Controllers...
Control Surface Present: D-Control Fader
Control Surface Present: D-Control Main
Control Surface Present: D-Control Fader
```

## Pro Tools Studio

Does not work yet, and this shim can't fix it. Studio is supposed to support the ICON (I don't know
about the other control surfaces), so this looks like a bug and not a choice. I have contacted Avid and
they are looking into why it stopped working. I will update this when I hear back.

What I see: with a Studio license (`authorized model: Green` in the Pro Tools log) Pro Tools gets as far
as fetching the raw socket and then never scans for Ethernet controllers. So after the Rosetta check
there is a second one that depends on the edition, and it sits inside the PACE-protected code. I am not
going there. For now this only works with Ultimate.

## Checking your own hardware

The shim logs every Rosetta query with its call stack and the answer it gave to `/tmp/rosetta_shim.log`.
`ROSETTA_SHIM_MATCH` sets which callers get "yes": comma-separated substrings of the (mangled) symbol
names, default `THWCMgr,PeripheralsDialog,Ether`. Empty means log only and always tell the truth, `*`
means yes to everyone.

If your controller doesn't show up, or after a Pro Tools update that renames things, run it log-only:

```bash
clang -arch arm64 -dynamiclib -o rosetta_shim.dylib rosetta_shim.c
rm -f /tmp/rosetta_shim.log
env -i /usr/bin/open --arch arm64 -a "Pro Tools" --env DYLD_INSERT_LIBRARIES="$PWD/rosetta_shim.dylib" --env ROSETTA_SHIM_MATCH=
```

Open Setup > Peripherals, quit, and read the log. Every stack that comes from your controller's code is
a gate. Put a substring of those function names in `ROSETTA_SHIM_MATCH` (next to the defaults) and try
again. Use `*` if you just want to know whether there is anything to win, but don't work like that: the
audio engine picks its thread count based on the same answer.

## When it doesn't work

None of these have to do with the hardware, they come from how Pro Tools gets started. The starter app
and `start.sh` avoid all of them.

- **No `/tmp/rosetta_shim.log` at all**: the shim was not loaded. macOS strips `DYLD_*` variables when
  you start through `nohup` or another system binary.
- **`Sys_PropertyTree … revenue … 0,000000` at startup**: Pro Tools was started with `LANG=nl_NL.UTF-8`
  (or another decimal-comma locale) in its environment. `open` passes the shell's environment on. Hence `env -i`.
- **"You do not have appropriate access privileges" or "Audio input is disabled"**: the binary was
  started straight from a terminal, and macOS then counts the terminal as the responsible app for
  Documents and the microphone. Start through `open`. That is my best explanation, I did not prove it separately.
- **"Open using Rosetta" is ticked in Finder**: then the x86_64 half starts and the arm64 shim is not
  loaded. The starter forces `--arch arm64`.

## Limits

- **It depends on Avid.** An update can remove the legacy drivers, rename the functions (then the filter
  no longer recognises them, see above) or drop the dyld entitlement. Keep the installer of a version that works.
- **EUCON gets the answer "Rosetta" once**, because it asks for its version info from within the
  controller code. I saw no effect (EUCON is reported present as usual), but the separation is not perfect.
- **Tested on one setup**, see the table above.
- **Not supported by Avid**, and I am not affiliated with them. This is a research setup that happens to
  run my desk, not a product. If it breaks your session you get to keep both pieces.

## Files

| File | What |
|---|---|
| `rosetta_shim.c` | the shim |
| `make_app.sh` | builds `/Applications/Pro Tools Legacy Hardware.app` |
| `start.sh` | same launch from the command line |
| `shim_test.c` | self-test: a controller-named caller gets 1, any other caller the truth. How to run is in the file |

## Disclaimer

I am just an enthusiastic Avid user who wants to keep using a desk he loves. No copyright infringement
is intended. This repo contains no Avid code and no part of Pro Tools, it does not modify Pro Tools and
it does not touch the copy protection. You need your own licensed copy of Pro Tools to use it. This
project is not affiliated with, endorsed by or supported by Avid. Pro Tools, ICON, D-Control, D-Command,
C|24, Command|8, XMON and EUCON are trademarks of Avid Technology, Inc. Use it at your own risk.
