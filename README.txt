DialogAway 1.3 - compact portable automatic dialog closer (MIT)
======================================================

QUICK START
1. Extract this folder somewhere writable. Exit the old DialogAway before running 1.3.
2. If upgrading, copy DialogAway.rules from your old folder next to the new EXE.
   Back up the old rules file first: version 1.3 reads the version 1.0 and 1.1 formats,
   then writes a new format when a rule or setting is saved. Version 1.0 cannot
   read the new format.
3. Run DialogAway.exe. It starts in the Windows notification area (system tray).
   Click the new white-window/red-cross icon to open the GUI. Windows may put
   it behind the hidden icons arrow. Running the EXE again opens an existing
   instance; DialogAway.exe --show opens the GUI on a fresh launch.
4. Open a known dialog. Click Pick button (F8), hover over the wanted button,
   press F8, and review and confirm the new rule.
5. Set Delay (ms) and click Apply. Default: 250 milliseconds.
   Valid range: 0 to 600000 ms (10 minutes). The setting is global and persistent.
6. Check Autostart with Windows to launch DialogAway in the tray at each
   Windows logon for your current user. Uncheck it to disable this behavior.
7. Minimize to the tray to keep monitoring. The window's X exits
   DialogAway, as does Exit in the tray menu. Pause/Resume is also in the tray menu.

COMPACT INTERFACE
The default client area is 328 x 188 pixels (title bar and window borders
are additional). Click Details to expand vertically to 350 pixels and
inspect the selected rule and last action; click Less to collapse it.
The rule list scrolls horizontally when long entries do not fit.
Minimizing replaces the old redundant Hide to tray button. The app always
starts in the tray, with the compact layout when first opened.
Existing 1.1 and 1.2 rules and settings need no conversion.

AUTOSTART
The checkbox reads and writes the current user Run registry entry:
  HKCU\Software\Microsoft\Windows\CurrentVersion\Run\DialogAway
No administrator privileges are required. The executable path is quoted and
uses --tray, including when a duplicate instance already exists. The checkbox
is off by default, reflects the entry for this executable, and saves immediately.
Enabling it from a different copy replaces the previous DialogAway startup entry.
If you move the portable EXE, re-enable startup from its new path. Disable
autostart before permanently removing a portable copy. Registry access failures
are reported or disable the checkbox if the current setting cannot be read.
Uninstalling the installed copy removes its matching startup entry. Windows
policy or other startup-management tools may prevent actual startup.

DELAY BEHAVIOR
The app checks for matching dialogs approximately every 50 ms. The delay starts
when a matching, visible, enabled dialog and unique enabled button are detected.
The match must still be valid when the delay expires. A mismatch, disabled
button, disappearance, pause, rule editing or a changed delay resets the pending
wait. 0 ms means send the click on the first successful detection. Delays are
best effort, not real-time guarantees: the scanning interval, target response,
Windows scheduling, and modal UI can cause additional latency. A sent message is
not a guarantee that the target has dismissed its dialog.

RULES AND SAFETY
Rules (including delay and pause state) are stored in DialogAway.rules alongside
the executable. The program matches the executable's full path, top-level
window title and class, readable static text, button class, caption and control
ID. No mouse movement or screen coordinate playback is used. It sends at most
one click attempt for a continuously visible detected dialog, and only clicks
when the complete rule matches. It does not force-hide windows. Do not automate
security, destructive, payment, or data-loss confirmations. Custom controls,
WPF, Qt, browser dialogs and elevated targets may not work. The tool does not
bypass Windows security boundaries.

NSIS INSTALLER PROJECT
DialogAway.nsi is an installer project for NSIS 3.x. The NSIS compiler was not
available in the build environment and the download attempt failed; therefore
this ZIP contains the compiled portable application and installer SOURCES, not
a compiled setup EXE. The installer script has not been compiled or run here.

On Windows, install NSIS 3.08 or another compatible NSIS 3.x version from https://nsis.sourceforge.io/Download and run
build-installer.cmd, or open DialogAway.nsi with MakeNSISW and compile it.
Expected output: DialogAway-1.3-Setup.exe.
On Linux with NSIS installed, run: makensis DialogAway.nsi

The installer is designed to install per user in %LOCALAPPDATA%\DialogAway,
without administrator rights, create a Start menu shortcut that opens the GUI,
register an uninstaller, and optionally launch the app in the tray at completion
(the finish-page checkbox is checked by default). Autostart at Windows logon is optional through the new GUI checkbox. Installation and uninstallation require the utility to be
closed first. Upgrades to the same folder and uninstallation retain the rules.
If migrating from 1.0 in a different folder, copy your saved rules manually
with both versions closed before launching 1.3. If setup has already started
the new app, exit it before copying rules and then start it again.

BUILD AND TEST STATUS
The supplied app is an unsigned 32-bit native Win32 executable (subsystem 6.01),
designed for 32- and 64-bit Windows 7 and later. No .NET or Visual C++ runtime is
required. It has been cross-compiled on Linux, and the PE imports and resources
have been inspected. Host-side mock regression tests cover exact rule matching,
unique buttons, disabled controls, pausing, one click per continuously visible
dialog, retry after hiding, blocked dispatch, timed matching, timer reset,
32-bit tick rollover, numeric validation, v1 rules migration, v2 persistence,
and per-user startup registry logic (mock registry).
It has not been run on Windows 7; the GUI, tray and installer require Windows
verification. The default 250 ms, 50 ms scan interval, global delay and X-to-exit
behavior are implementation choices; autostart is opt-in.

SOURCE BUILD (Linux)
  python3 build.py
  clang -fshort-wchar -ffunction-sections -fdata-sections -O1 -Wl,--gc-sections test_logic.c -o build/test_logic
  ./build/test_logic
Requires Python 3, clang and lld-link. The embedded .res is supplied; regenerate
it with python3 make_icon.py (requires Pillow). DialogAway.ico and the PNG
preview are generated by that script. DialogAway-setup.ico uses the same design
at 16, 32, 48 and 64 pixels. Full MIT-licensed source is provided.
