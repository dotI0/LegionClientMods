# LegionClientMods for WoW Legion 7.3.5

LegionClientMods includes a [login fix](#login-fix) for a hang when entering the
world. It can also autofill your saved password on the login screen and enable
up to 50 characters per realm on compatible servers.

> [!WARNING]
> Windows Smart App Control must be disabled for this application to work properly.
> 
> How to disable Smart App Control on Windows 11:
> 1. Open the Start Menu and search for Windows Security.
> 2. Navigate to App & browser control.
> 3. Click on Smart App Control settings.
> 4. Select Off to disable Smart App Control.
> 5. Confirm the change if prompted.
> 6. Restart the application.

> [!CAUTION]
> **Antivirus detections**
>
> This launcher intentionally injects the included fix DLL into `Wow-64.exe` and patches the running client to fix the world-entry hang. These techniques are also used by malware, which can cause antivirus software to flag the launcher.
>
> If your antivirus blocks it, you may need to add an exception for the launcher and fix DLL. Only allow files from a source you trust. Do not disable your antivirus or exclude your entire game folder.
>
> DLL injection is intentional here and does not, by itself, mean the application is malware. The complete source code is available in this repository. If you do not trust the provided binaries, you are welcome to review the code and build the application yourself.

## Login fix

If the loading bar stalls just before it fills when you click **Enter World**,
start WoW through `LegionClientModsLauncher.exe`. The launcher enables the fix
automatically on these Windows x64 Legion clients:

- **7.3.5.26972**: tested in-game.
- **7.3.5.26365**: tested in-game.

The launcher selects a profile by its runtime signatures, not by the
executable name, version metadata, or file hash. The DLL checks the selected
layout again before changing anything. Other builds may start but will not
receive the fix.

No client executable, credentials, logs, or server files are included.

## Start

- Keep `LegionClientModsLauncher.exe` and `LegionClientMods.dll` together. The
  launcher looks for `Wow-64.exe` next to itself or one directory above. If
  neither is found, it asks you to select the client executable. WoW starts
  with its own directory as the working directory.
  Update existing shortcuts and launch scripts to use the new launcher name.
- By default, the launcher leaves the cache alone, uses no priority override,
  passes no extra WoW arguments, and writes no log.
- Start `Wow-64.exe` normally to play without the fix. Neither the original
  client executable nor its `version.dll` is replaced.

## Arguments

- `-log`: Write `WowLoginLauncher-<launcher PID>.log` beside the DLL. It
  records the startup steps and why the fix could not be loaded or activated,
  even if the launcher closes before you can read its console. It also records
  the WoW PID and the DLL log filename on success. The DLL writes its own
  `WowLoginRepair-<WoW PID>.log` once its diagnostics start; a
  `repair ... result=detached` entry records a repaired watcher. The folder
  must be writable. Do not include generated logs when distributing the package.
- `-clear-cache`: Remove only the `Cache` directory next to the selected
  client. If the directory exists, wait one second after removal and verify
  it is gone before starting WoW. A missing cache needs no delay. Junctions
  and other reparse points are refused.
- `-high`: Start WoW with Windows' High process priority. This is a launcher
  option, not a WoW argument.
- `-50-chars`: Opt in to the 50-character selection-screen limit on build
  **7.3.5.26972** or **7.3.5.26365**. Requires the matching server-side support
  described below.
  This option does not enable logging and is not passed to WoW.
- `-remember-password`: Enable password autofill for the selected client. The
  launcher asks for your WoW login when there is no saved login for the
  configured portal.
- `-config "filename.wtf"`: Select a config in the client's `WTF` folder. This
  WoW argument also determines which file password autofill reads.
- `-forget-password`: Delete the saved login for the selected client and exit.
- `--client "path\to\Wow-64.exe"`: Select a client executable explicitly,
  including one with a different filename.

All other arguments, including `-console`, are passed to WoW in the order
given. Quote arguments containing spaces. Launcher options can be mixed with
WoW arguments; everything after `--` is passed to WoW as-is.

```cmd
LegionClientModsLauncher.exe
LegionClientModsLauncher.exe -console -high -log -clear-cache
LegionClientModsLauncher.exe --client "D:\Games\Legion\Wow-Test.exe" -log -- -console
LegionClientModsLauncher.exe -50-chars -log
```

## Save your WoW Legion password

Run `LegionClientModsLauncher.exe -remember-password` and enter your WoW account
and password in the Windows prompt. The launcher writes `LegionClientMods.login`
next to the selected client executable. That directory must be writable.
Password autofill reads the portal from `WTF/Config.wtf` by default. If that
file is missing, it can use a single alternative `.wtf` file in the same folder.
For clients with several configs, use `-config` to select the active one.

```cmd
LegionClientModsLauncher.exe -remember-password -config "My Legion.wtf"
```

If the launcher cannot read the portal, enter your password in WoW.

Windows DPAPI protects the saved login under your Windows account. Run with
`-remember-password` on subsequent launches to fill the login screen when it
appears, then click Log In yourself. It also fills the screen when you return
from character selection or after a disconnect.

The portal must match and the account field must be empty or match the saved
account. A filled password field takes precedence. To change the saved login,
run with `-forget-password` and then start with `-remember-password` again.
Keep the login file on the machine where you created it.

## More than 16 characters per realm

The login repair still supports both client builds listed above. The optional
`-50-chars` extension supports **7.3.5.26972** and **7.3.5.26365**, with a
separate runtime-signature profile for each build. If the requested extension
cannot start, the launcher explains why;
the already active login repair remains active.

This mode maintains the stock GlueXML `MAX_CHARACTERS_PER_REALM` value at 50
instead of 16, using the client's UI thread. It leaves other nonstandard values
alone. It does not add a selection cache, change character GUIDs, or replace
the character-sorting logic. No executable or GlueXML file is rewritten.
On both supported builds, the launcher applies the limit after GlueXML settles
at startup or when returning from the world. The client handles roster refreshes.
Restart WoW without `-50-chars` to return to the stock interface.

The server must separately permit the additional characters. For example:

```ini
CharactersPerAccount = 50
CharactersPerRealm = 50
```

The server's character-reordering packet must also support up to 50 entries;
changing only its configuration is not sufficient on an unmodified core.
Its position values are byte-sized sort keys (for example 10, 20, 30), not
roster indexes from 0 to 49. A server-side index check would reject valid
reordering requests.
The extension does not bypass server checks or create any characters itself.

With `-log`, the launcher records whether the UI-thread override was installed
or why it failed. That confirms installation, not a complete 50-character
gameplay test. Test creation beyond 16, scrolling, reordering, restoring and
logging in on a test account first. Also test returning with more than 16
characters using the unmodified client before relying on that fallback.

## Build

Close the launcher and WoW before rebuilding. In an x64 Native Tools Command
Prompt for Visual Studio, run `source\build.cmd`. It builds both the EXE
and DLL and embeds `source\icon.ico` in the launcher. Use the rebuilt files
together; do not mix them with older versions. No third-party build
dependencies are required.

The new launcher requires the versioned DLL entry point so an older DLL cannot
silently acknowledge `-50-chars` without applying it. The updated DLL retains
the old entry point for existing launchers, with the original logging-only
behavior.
