# Changes

Versions of the njz3 fork (branch `dev/mame-racer`), numbered MAJOR.MINOR.PATCH in `Version.txt`:
PATCH for a bug fix, MINOR for a new feature. Each release commit is tagged `v<version>`; a build
between two tags is named `<version>.<commits since the tag>-g<commit>` (see `Write-Version.ps1`).
`Make-Release.ps1` builds the release zip.

## Unreleased

- The effects are created one at a time when the plugin opens the wheel, with a pause of 50 ms before each one (about
  half a second in all): the vJoy driver sometimes refuses a command that closely follows another one.
- MAME: the game should no longer crash now and then at startup with a vJoy wheel. vJoy sometimes refuses a command
  (about one effect in 500 when they are created in a loop, and also when BackForceFeeder closes), and the pid.dll of
  Windows crashes when the refused command is the one that creates an effect. The command is now sent again
  (Core/PidRetry.cpp). The other games are not changed.
- MAME: the plugin should no longer block now and then at startup (no force at all, and Esc ignored). The DirectInput
  of Windows can wait for ever in Acquire when MAME and SDL open the wheel at the same time, or when SDL opens it again
  while a last read is still coming: these calls now take turns, and SDL reads the state of the wheel instead of using
  a DirectInput event queue (Core/DirectInputLock.cpp). The other games are not changed.
- MAME: Virtua Formula (vformula) is handled as Virtua Racing: same force code, same settings (VirtuaRacing in
  FFBPlugin.ini), same page in the GUI. In MAME it only gets the effects that need no command (Force Spring Effect,
  damper): in a race the game sends no command to a Motor PCB, unlike Virtua Racing, but the state of the car to the
  computer of its moving cabinet, which is not emulated.
- MAME: Battle Gear (batlgear) and Battle Gear 2 (batlgr2, batlgr2a) have their force feedback, with their pages in
  the GUI and their settings in FFBPlugin.ini (BattleGear, BattleGear2). They need MAME njz3 mame3d, whose Type Zero
  driver sends their wheel motor as `wheel_motor` in the encoding of Speed Up: the I/O CPU of the game writes a
  level (0-15) and a side once a frame, and in a race the force pulls the wheel back to the centre, stronger the
  further it is turned, and at the crashes. No force while the game starts or in its menus. Battle Gear 2 writes
  the same ports, but its force in a race is not measured yet.
- MAME: Dangerous Curves (dangcurv, dangcurvj) and Aqua Jet have their force feedback, with their pages in the GUI
  and their settings in FFBPlugin.ini (DangCurv, AquaJet). Dangerous Curves drives its wheel motor like Side by Side,
  through `wheel_motor`, and is decoded the same way: in a race its force pulls the wheel back to the centre. (The
  2.1.0.29 build reversed it, after a test that set the wheel input from Lua, which skips the PORT_REVERSE of the
  game's wheel: on a cabinet it pushed the wheel outwards.) Aqua Jet has no wheel motor: the air spring
  that shakes its jet ski (`mcuout7`, on for 0.15 to 1.4 s about twice a second in a race) is played as a vibration,
  with the sine and rumble settings, like the wheel vibration of Double Axle. The other Side by Side versions of
  MAME (sidebsj, sidebsja, sidebsjb, sidebs2u) are known too. Cyber Cycles and Alpine Racer have no force feedback
  hardware (lamps; a lock of the steps between games).
- Side by Side 1 and 2, Dangerous Curves: no force while the game starts. At power on these games write 16 to
  `wheel_motor` for 8 to 17 s before they set their motor to idle (30 or 31), and the plugin played it as a force of
  about 50% that pulled the wheel to one side. The motor is now read from its first idle value on.
- GUI: the Sine Period of Double Axle is saved as SinePeriodDAxle, the setting the plugin reads (it was saved as
  SinePeriodDAxlet).
- MAME: Hard Drivin', Hard Drivin' Airborne, Race Drivin', Afterburner II and Alien 3 have their force feedback,
  recoil or seat vibration. MAME 0.289 names the outputs of their main board `mainpcb:wheel`, `mainpcb:lamp1`,
  `mainpcb:Player1_Gun_Recoil`, and the plugin only knew the short names. Every board now takes both. Out Runners
  and Super Monaco GP, which already listed the `mainpcb:` names, are unchanged. Not tested in these games yet.
- Releases are 7z archives only: BuildAll.cmd packs all the games in "FFB Arcade Plugin <version>.7z" (it made a
  zip of the same files too, about 110 MB against about 15 MB), and Make-Release.ps1 the MAME release in
  `FFBArcadePlugin-<version>-njz3-windows-x64.7z` with its .sha256 (was a zip) with 7-Zip.
- Tests: the differential test of the refactor is in the repository, `python Tests/difftest.py`. It compiles the
  games of the last commit and of the working tree into a test program, runs every game, rom and emulator window
  in both, in 32 and 64 bits, and lists the games whose effects, memory writes, hooks or settings changed
  (Tests/README.md).
- Code: every game is a class of `Core/` (base `ffb::Game`, effects through `ffb::Wheel`, memory through
  `ffb::Memory` with named, typed addresses, hooks through `ffb::Hooks`), the force feedback boards of the emulated
  games are classes of `Hardware/`, the MAME/Supermodel/Flycast games a table, the settings `ffb::Config`, and the
  versions of a game share a base class. The plugin is compiled as C++17. No change of behaviour: a differential
  test of the old and the new code, on all the games and roms, gives the same effects (see REFACTOR.md, which
  also lists the bugs found on the way, kept for now).
- The user guide shipped with the plugin is now Markdown, FFBPluginReadme.md (was FFBPluginReadme.txt). Its list of
  MAME games is split into the games that need nothing else, the games that need a setting (one paragraph each:
  Virtua Racing, Rave Racer, Cruis'n Exotica, Over Rev, Super Monaco GP, Super GT 24h) and the games that do not
  work yet. README.md keeps the build, version and release notes and points to it.
- BuildAll.cmd names its archives of all the games with the full version of the build, e.g.
  "FFB Arcade Plugin 2.1.0.6-g09c2657.zip" (was the MAJOR.MINOR.PATCH of Version.txt only), and starts them empty.
  Built from a clean Release.Win32, the 32-bit game folders lacked SDL2.dll: the SDL2 package copies it after the
  post-build step that fills the folders. The post-build step now copies it first.
- GUI: Hummer (GameId 85) has its pages, the ones of Hummer Extreme, which has the same settings, and BuildAll.cmd
  puts FFBPluginGUI.exe in its folder.
- Cars (Raw Thrills, GameId 86), whose code came with the sync with Boomslangnz's plugin, has a profile at last:
  a [Cars] section in FFBPlugin.ini, so a "Cars" folder in the release (32-bit dinput8.dll, which its sdaemon.exe
  imports), and a GUI page (feedback length, rumble, alternative FFB, power mode, double constant, global forces).
- FNF, FNF Drift, FNF SuperCars: the effects are changed, or stopped, only when the force the game writes changes.
  They were played at each write, that is at each frame: 442771 effects in a minute of FNF Drift at a high frame
  rate. The force is now the constant effect that lasts until it is changed (ConstantInf), and so is the rumble.
- The default centering and friction, Springi and ConstantInf are infinite effects, started once and then only
  updated, as in Endprodukt's plugin. The builds 2.1.0.13 to 2.1.0.25 played them for 1 s and started them again
  every 300 ms, so that they end by themselves when the game is killed (TerminateProcess). But starting a playing
  effect restarts it, and wheels cut the force for a moment: a user had cut-offs in Speed Up, whose force is held
  for long. Seen at the vJoy level in a race of Speed Up: the constant force and the default centering were
  started again about every 315 ms; they are now started once. The cost is back: a killed game leaves its last
  force on the wheel. The default centering is still updated rather than restarted when it is set again, and a
  DefaultFriction of 0 is not played. The FNF rumble still lasts 1 s, renewed every 300 ms while the force is
  not 0.
- Exit: the forces are stopped and the devices closed when the game calls ExitProcess (hooked), while its
  threads still run, instead of in DLL_PROCESS_DETACH, where the other threads have been killed, maybe holding
  an SDL lock, which could hang the exit. DLL_PROCESS_DETACH only stops the forces if that did not happen.
  Flycast is still ended with TerminateProcess, now after the forces are stopped and its ProcessID cleared.
- The plugin can no longer be unloaded before the process exits (FreeLibrary would have left its threads,
  window and hooks running code that is gone), and FFBPluginGUI.exe no longer starts the outputs threads.
- Leaks fixed: a thread for each gear change in Wangan Midnight Maximum Tune 5 to 6RR (the effect is now
  played by the FFB loop), a thread at each loop while Demul's error popup is open, a voice object each time
  the force is spoken (and its release after CoUninitialize when the plugin was unloaded), the memory region
  copied by the pattern scan that finds a match, the DirectInput8Create wrapper, the joysticks opened while
  looking for the one with haptics.
- MAME outputs: names cut to fit the log buffer (a network line can be 4 KB); dead id cache removed; no
  crash once the "MAME64.dll is missing!" message is closed (the network outputs still work).

## 2.1.0 (2026-11-12)

First numbered version of the fork, after Boomslangnz's 2.0.0.54.

- MAME racing games of Endprodukt's FFBPluginRacerMAME and of its GUI, ported on top of the refactored plugin:
  Model 2 (Daytona USA, Sega Rally, Indy 500, Sega Touring Car, Over Rev, Super GT 24h), Driver's Edge, Speed Up,
  Cruis'n Exotica, Side by Side 1 and 2, Super Monaco GP and more; the support of the other games is kept.
- ConstantInf effect (one infinite constant effect, updated in place) and `UseConstantInf`.
- No crash when the wheel has no haptic support or lacks some effects (PR #108).
- MAME no longer crashes on exit: use-after-free of the name of the last output; leaks of 256 bytes every 16 ms
  fixed in the MAME and M2Emulator code.
- The C/C++ runtime is linked statically: the plugin needs only SDL2.dll and Windows DLLs.
- FFB strength adjusted with keyboard keys too.
- Network outputs: besides `-output windows` (MAME64.dll), the plugin reads MAME's `-output network`,
  Supermodel's `-outputs=net` and Flycast's network output (TCP port 8000), and listens, shared, on UDP port
  8001 for the broadcast that announces another TCP port, as BackForceFeeder does. `MAMENetworkOutputs` and
  `NetworkOutputsUdpPort` in FFBPlugin.ini.
- The wheel is found again when its GUID was saved in FFBPlugin.ini with another SDL version: SDL 2.26 and later
  put a CRC in bytes 2-3 of the GUID, which made the cabinets' DeviceGUID match no device.
- GUI: the MAME, Demul and FFB test pages list the wheels again; the MAME game list has all the pages,
  in 4 columns, with its "Go Back To Previous Menu" link.
- Version: dinput8.dll and FFBPluginGUI.exe carry the version in their file properties, the GUI shows it in
  its title (with the dinput8.dll's when it differs), and the plugin writes it, with SDL's, at the top of
  FFBlog.txt.
