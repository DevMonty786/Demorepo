# Using WineSkin inside Winlator (Wine 10.10 custom)

WineSkin is a normal Windows program. Run `wineskin.exe` from inside a Winlator container
(copy the zip to the phone, unzip it, and start the exe via the container's "Run" / file picker).
Use the **x86_64** build first; the **i686** build is for 32-bit-only containers.

## Where the Wine DLLs live

The GUI pre-fills the two folders every container has:

* `C:\windows\system32` - 64-bit DLLs of the container's prefix
* `C:\windows\syswow64` - 32-bit DLLs (if present)

Optionally also patch Wine's own runtime copy so *new* containers get the skin. From inside Wine it is
reachable through the `Z:` drive; browse to the `lib\wine` folder of Winlator's Wine, which contains
`x86_64-windows` and `i386-windows` (typically somewhere under `...\files\imagefs\opt\wine\lib\wine`;
the exact location depends on your Winlator build - use Browse and look for those two folder names).
Pick the `lib\wine` folder; WineSkin patches both sub-folders that exist.

Which copy Wine really loads depends on the build (a full PE copy in `system32` or the one in `lib\wine`),
so patching both is the safe choice.

## Getting your Windows files (not included - copyright)

Copy these from **your own licensed** Windows 7/10/11 into one folder on the phone and point
"native Windows DLL folder" at it:

| File | Where on Windows |
|---|---|
| shell32.dll, comdlg32.dll, user32.dll, imageres.dll, ddores.dll | `C:\Windows\System32` |
| comctl32.dll (the **v6** one) | `C:\Windows\WinSxS\<arch>_microsoft.windows.common-controls_6.0...` |
| win32u.dll, uxtheme.dll | `C:\Windows\System32` (nothing to transplant; optional) |
| `aero.msstyles` (optional) | `C:\Windows\Resources\Themes\aero\` (Win7) |

`System32\comctl32.dll` on Windows is the old v5.82 control library; the modern look is in the WinSxS copy.

## Workflow

1. Choose *Windows style*, set the native folder, press **Scan** - every row should say `ready`.
2. Tick **Dry run** and press **Apply skin** once to read the log.
3. Untick it, **Apply skin**. A backup of each Wine DLL goes to `.wineskin-backup` beside it.
4. Restart the container (or run `wineboot -k`) so processes reload the DLLs.
5. **Restore originals** copies the backups back at any time.

If Wine/Winlator later refreshes the prefix (container update, "reset"), re-apply.
