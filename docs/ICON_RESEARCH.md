# Icon research: what Wine 10.10-custom actually contains

Everything below was read from the source tree you uploaded (`winlator2Win.zip`,
dlls `comctl32 comdlg32 gdi32 gdiplus shell32 shlwapi user32 uxtheme win32u winex11.drv ...`).
Nothing here was guessed from memory of Windows internals unless marked **(unverified)**.

## 1. Which Wine DLLs hold icons / bitmaps / cursors at all?

| Wine DLL | Icons | Bitmaps | Cursors | Notes |
|---|---|---|---|---|
| `shell32.dll` | 187 icon ids with an image (of 191 ids defined; table below) | - | - | the main target; icons are in `shell32/resources/*.ico` |
| `comctl32.dll` | 7 icon ids (4 distinct tooltip/drag images) | 8 toolbar/check bitmaps | 4 | `comctl32.rc` |
| `comdlg32.dll` | 10 (string-named) | 1 (`fontpics`) | - | file/print dialog icons |
| `user32.dll` | 8 | 35 (`OBM_*`) | 28 | caption buttons, arrows, check boxes |
| `win32u.dll` | **none** | none | none | only code; nothing to skin |
| `uxtheme.dll` | **none** | none | none | only `version.rc`; the visual style is an external `.msstyles` file selected via registry |
| `gdi32/gdiplus/shlwapi/winex11.drv` | none worth skinning | | | version info only |

Consequences for this tool:

* `win32u.dll` and `uxtheme.dll` are accepted in the profile (you asked for them) but the engine
  reports "nothing to replace" and leaves them untouched. The *look* controlled by `uxtheme`
  comes from a `.msstyles` file - use the **Registry** window to point Wine at one.
* `imageres.dll` and `ddores.dll` do not exist in Wine. They are resource-only on Windows, so the
  tool simply **copies your own file in** (`install` directive). Programs and shortcuts that
  reference `imageres.dll,-NN` then resolve. (Your list says `ddorse.dll`; the real name is `ddores.dll`.)
* `ctl3d32.dll` is a 1990s code DLL that modern Windows no longer ships; the profile only transplants
  resources into Wine's own stub if your Windows install happens to have one. It is **never** copied
  over Wine's, because that would replace working code with a foreign binary.

## 2. Why "same id" matching is the default

The Wine header says it directly: `/* these IDs are the same as on native */` (`shell32/shresdef.h`),
and Wine numbers its shell icons with the classic Windows ids (1 file, 3 window, 4 folder,
5 open folder, 8 floppy, 9 drive, 15 network, 16 my computer ... 54 unknown drive, 133+ ...).
So the engine's `auto icon on` replaces every Wine icon group whose id also exists in the native
`shell32.dll`. Ids that only Wine has stay as they are.

What this **cannot** know without your DLLs is whether a given id still shows the *same concept* in
Windows 10/11 (Microsoft re-assigned some ids over the years, and Windows 11 moved many icons to
`imageres.dll`). That is what the **Icon browser** and `wineskin-cli compare wine.dll native.dll`
are for: open both files, look at id N in each, and add an explicit line when they differ:

```
[shell32.dll]
icon 8 = imageres.dll:27     ; wine id 8 (floppy) <- imageres id 27   (example syntax only)
skip icon 148                ; keep Wine's own
```

## 3. Wine shell32 icon ids (from `shresdef.h` + `shell32.rc`)

| ID | Wine symbol | Wine source icon |
|---:|---|---|
| 1 | `IDI_SHELL_FILE` | `document.ico` |
| 2 | `IDI_SHELL_DOCUMENT` | `document.ico` |
| 3 | `IDI_SHELL_WINDOW` | `window.ico` |
| 4 | `IDI_SHELL_FOLDER` | `folder.ico` |
| 5 | `IDI_SHELL_FOLDER_OPEN` | `folder.ico` |
| 6 | `IDI_SHELL_5_12_FLOPPY` | `disk_drive.ico` |
| 7 | `IDI_SHELL_3_14_FLOPPY` | `disk_drive.ico` |
| 8 | `IDI_SHELL_FLOPPY` | `disk_drive.ico` |
| 9 | `IDI_SHELL_DRIVE` | `drive.ico` |
| 10 | `IDI_SHELL_NETDRIVE` | `drive.ico` |
| 11 | `IDI_SHELL_NETDRIVE2` | `drive.ico` |
| 12 | `IDI_SHELL_OPTICAL_DRIVE` | `disk_drive.ico` |
| 13 | `IDI_SHELL_RAMDISK` | `ramdisk.ico` |
| 14 | `IDI_SHELL_ENTIRE_NETWORK` | `internet.ico` |
| 15 | `IDI_SHELL_NETWORK` | `network.ico` |
| 16 | `IDI_SHELL_MY_COMPUTER` | `mycomputer.ico` |
| 17 | `IDI_SHELL_PRINTER` | `printer.ico` |
| 18 | `IDI_SHELL_MY_NETWORK_PLACES` | `network.ico` |
| 19 | `IDI_SHELL_COMPUTERS_NEAR_ME` | `network.ico` |
| 20 | `IDI_SHELL_FOLDER_SMALL_XP` | `folder.ico` |
| 21 | `IDI_SHELL_RECENT_DOCUMENTS` | `recent.ico` |
| 22 | `IDI_SHELL_SETTINGS` | `settings.ico` |
| 23 | `IDI_SHELL_SEARCH` | `search.ico` |
| 24 | `IDI_SHELL_HELP` | `help.ico` |
| 25 | `IDI_SHELL_RUN` | `window.ico` |
| 26 | `IDI_SHELL_SLEEP` | `sleep.ico` |
| 27 | `IDI_SHELL_EJECT` | `eject.ico` |
| 28 | `IDI_SHELL_SHUT_DOWN` | `shutdown.ico` |
| 29 | `IDI_SHELL_FOLDER_OPEN_LARGE` | `folder.ico` |
| 30 | `IDI_SHELL_SHORTCUT` | `shortcut.ico` |
| 31 | `IDI_SHELL_FOLDER_OPEN_SMALL` | `folder.ico` |
| 32 | `IDI_SHELL_EMPTY_RECYCLE_BIN` | `-` |
| 33 | `IDI_SHELL_FULL_RECYCLE_BIN` | `trash.ico` |
| 34 | `IDI_SHELL_MODEM_FOLDER` | `folder.ico` |
| 35 | `IDI_SHELL_DESKTOP` | `desktop.ico` |
| 36 | `IDI_SHELL_CONTROL_PANEL` | `control.ico` |
| 37 | `IDI_SHELL_APP_FOLDER` | `folder_app.ico` |
| 38 | `IDI_SHELL_PRINTERS_FOLDER` | `folder.ico` |
| 39 | `IDI_SHELL_FONTS_FOLDER` | `folder.ico` |
| 40 | `IDI_SHELL_START_MENU` | `startmenu.ico` |
| 41 | `IDI_SHELL_MUSIC_CD` | `optical_disc.ico` |
| 42 | `IDI_SHELL_TREE` | `menu.ico` |
| 43 | `IDI_SHELL_REMOTE_FOLDER` | `folder.ico` |
| 44 | `IDI_SHELL_FAVORITES` | `favorites.ico` |
| 45 | `IDI_SHELL_LOG_OFF` | `shutdown.ico` |
| 46 | `IDI_SHELL_SEARCH_FOLDER` | `search.ico` |
| 47 | `IDI_SHELL_UPDATE` | `update.ico` |
| 48 | `IDI_SHELL_SECURITY` | `security.ico` |
| 49 | `IDI_SHELL_CONFIRM_SHUTDOWN` | `shutdown.ico` |
| 50 | `IDI_SHELL_BLANK1` | `blank.ico` |
| 51 | `IDI_SHELL_BLANK2` | `blank.ico` |
| 52 | `IDI_SHELL_BLANK3` | `blank.ico` |
| 53 | `IDI_SHELL_BLANK4` | `blank.ico` |
| 54 | `IDI_SHELL_UNKNOWN_DRIVE` | `drive.ico` |
| 133 | `IDI_SHELL_FILES` | `document.ico` |
| 134 | `IDI_SHELL_FILE_SEARCH` | `search.ico` |
| 135 | `IDI_SHELL_SYSTEM_SEARCH` | `search.ico` |
| 137 | `IDI_SHELL_CONTROL_PANEL_XP` | `-` |
| 138 | `IDI_SHELL_PRINTERS_FOLDER_XP` | `folder.ico` |
| 139 | `IDI_SHELL_ADD_PRINTER` | `printer.ico` |
| 140 | `IDI_SHELL_REMOTE_PRINTER` | `printer.ico` |
| 141 | `IDI_SHELL_TO_FILE_PRINTER` | `printer.ico` |
| 142 | `IDI_SHELL_TRASH_FILE` | `trash.ico` |
| 143 | `IDI_SHELL_TRASH_FOLDER` | `trash.ico` |
| 144 | `IDI_SHELL_TRASH_MIXED` | `trash.ico` |
| 145 | `IDI_SHELL_FILE_OVERWRITE` | `trash.ico` |
| 146 | `IDI_SHELL_FOLDER_OVERWRITE` | `trash.ico` |
| 147 | `IDI_SHELL_FOLDER_RENAME` | `-` |
| 148 | `IDI_SHELL_INSTALL` | `install.ico` |
| 151 | `IDI_SHELL_CONFIG_FILE` | `config.ico` |
| 152 | `IDI_SHELL_TEXT_FILE` | `document.ico` |
| 153 | `IDI_SHELL_BATCH_FILE` | `window.ico` |
| 154 | `IDI_SHELL_LIBRARY_FILE` | `library.ico` |
| 155 | `IDI_SHELL_SYSTEM_FONT` | `document.ico` |
| 156 | `IDI_SHELL_TRUETYPE_FONT` | `document.ico` |
| 157 | `IDI_SHELL_POSTSCRIPT_FONT` | `document.ico` |
| 160 | `IDI_SHELL_RUN2` | `window.ico` |
| 161 | `IDI_SHELL_CONFIRM_DELETE` | `trash.ico` |
| 165 | `IDI_SHELL_BACKUP` | `copy.ico` |
| 166 | `IDI_SHELL_DISK_CHECK` | `drive.ico` |
| 167 | `IDI_SHELL_DEFRAGMENT` | `drive.ico` |
| 168 | `IDI_SHELL_DEFAULT_PRINTER` | `-` |
| 169 | `IDI_SHELL_DEFAULT_REMOTE_PRINTER` | `-` |
| 170 | `IDI_SHELL_DEFAULT_TO_FILE_PRINTER` | `-` |
| 171 | `IDI_SHELL_TREEVIEW` | `menu.ico` |
| 172 | `IDI_SHELL_NETWORK_FOLDER` | `folder.ico` |
| 173 | `IDI_SHELL_FAVORITES_FOLDER` | `favorites.ico` |
| 174 | `IDI_SHELL_CHECKLIST_FOLDER` | `folder.ico` |
| 175 | `IDI_SHELL_NET_CONNECTIONS` | `network.ico` |
| 176 | `IDI_SHELL_NEW_WEB_FOLDER` | `folder.ico` |
| 177 | `IDI_SHELL_VISUAL_SETTINGS` | `settings.ico` |
| 178 | `IDI_SHELL_NEW_WEB_PAGE` | `document.ico` |
| 179 | `IDI_SHELL_REMOTE_CONNECTION` | `internet.ico` |
| 180 | `IDI_SHELL_WINDOW_ON_MONITOR` | `mycomputer.ico` |
| 181 | `IDI_SHELL_DESKTOP_ON_MONITOR` | `mycomputer.ico` |
| 182 | `IDI_SHELL_WINDOW_WITH_SIDEBAR` | `window.ico` |
| 183 | `IDI_SHELL_WINDOW_WITHOUT_SIDEBAR` | `window.ico` |
| 184 | `IDI_SHELL_MAXIMIZED_WINDOW` | `window.ico` |
| 185 | `IDI_SHELL_FLOATING_WINDOWS` | `window.ico` |
| 186 | `IDI_SHELL_ONE_CLICK_OPEN` | `folder.ico` |
| 187 | `IDI_SHELL_TWO_CLICK_OPEN` | `folder.ico` |
| 191 | `IDI_SHELL_EMPTY_RECYCLE_BIN_95` | `trash.ico` |
| 192 | `IDI_SHELL_FULL_RECYCLE_BIN_95` | `trash.ico` |
| 193 | `IDI_SHELL_WEB_FOLDERS` | `internet.ico` |
| 194 | `IDI_SHELL_PASSWORDS` | `security.ico` |
| 196 | `IDI_SHELL_FAX` | `printer.ico` |
| 197 | `IDI_SHELL_DEFAULT_FAX` | `printer.ico` |
| 198 | `IDI_SHELL_DEFAULT_NETWORK_FAX` | `printer.ico` |
| 199 | `IDI_SHELL_NETWORK_FAX` | `printer.ico` |
| 200 | `IDI_SHELL_RESTRICTED` | `restricted.ico` |
| 210 | `IDI_SHELL_DEFAULT_FOLDER` | `folder.ico` |
| 220 | `IDI_SHELL_USERS` | `users.ico` |
| 221 | `IDI_SHELL_POWER_OFF` | `shutdown.ico` |
| 222 | `IDI_SHELL_DVD` | `optical_disc.ico` |
| 223 | `IDI_SHELL_DOCUMENTS` | `document.ico` |
| 224 | `IDI_SHELL_VIDEO_FILE` | `video.ico` |
| 225 | `IDI_SHELL_AUDIO_FILE` | `audio.ico` |
| 226 | `IDI_SHELL_IMAGE_FILE` | `image.ico` |
| 227 | `IDI_SHELL_MULTIMEDIA_FILE` | `video.ico` |
| 228 | `IDI_SHELL_MUSIC_CD_95` | `optical_disc.ico` |
| 229 | `IDI_SHELL_CARD_READER` | `disk_drive.ico` |
| 230 | `IDI_SHELL_ZIP_DRIVE` | `disk_drive.ico` |
| 231 | `IDI_SHELL_DOWNLOAD` | `blank.ico` |
| 232 | `IDI_SHELL_DOWNLOAD_EMBLEM` | `blank.ico` |
| 233 | `IDI_SHELL_REMOVABLE_DISK` | `disk_drive.ico` |
| 234 | `IDI_SHELL_BAD_REMOVABLE_DISK` | `disk_drive.ico` |
| 235 | `IDI_SHELL_MY_DOCUMENTS` | `mydocs.ico` |
| 236 | `IDI_SHELL_MY_PICTURES` | `mydocs.ico` |
| 237 | `IDI_SHELL_MY_MUSIC` | `mydocs.ico` |
| 238 | `IDI_SHELL_MY_VIDEOS` | `mydocs.ico` |
| 239 | `IDI_SHELL_MSN` | `internet.ico` |
| 240 | `IDI_SHELL_DELETE` | `trash.ico` |
| 241 | `IDI_SHELL_MOVE` | `move.ico` |
| 242 | `IDI_SHELL_RENAME` | `rename.ico` |
| 243 | `IDI_SHELL_COPY` | `copy.ico` |
| 244 | `IDI_SHELL_UPLOAD` | `internet.ico` |
| 245 | `IDI_SHELL_PRINT` | `printer.ico` |
| 246 | `IDI_SHELL_PLAY` | `play.ico` |
| 247 | `IDI_SHELL_INTERNET_RADIO` | `internet.ico` |
| 251 | `IDI_SHELL_UPLOAD_PHOTO` | `internet.ico` |
| 252 | `IDI_SHELL_PRINT_PHOTO` | `printer.ico` |
| 254 | `IDI_SHELL_EMPTY_RECYCLE_BIN2` | `trash.ico` |
| 258 | `IDI_SHELL_NEW_NETWORK_FOLDER` | `folder.ico` |
| 260 | `IDI_SHELL_WRITE_DISC` | `optical_disc.ico` |
| 261 | `IDI_SHELL_DELETE_FILE` | `trash.ico` |
| 262 | `IDI_SHELL_ERASE_DISC` | `trash.ico` |
| 263 | `IDI_SHELL_HELP2` | `help.ico` |
| 264 | `IDI_SHELL_TO_FOLDER` | `folder.ico` |
| 266 | `IDI_SHELL_BURN_DISC` | `optical_disc.ico` |
| 267 | `IDI_SHELL_SHARED_FOLDER` | `folder.ico` |
| 269 | `IDI_SHELL_USERS_XP` | `users.ico` |
| 271 | `IDI_SHELL_INSTALL_XP` | `install.ico` |
| 272 | `IDI_SHELL_MULTIFUNCTION_PRINTER` | `printer.ico` |
| 273 | `IDI_SHELL_INTERNET` | `internet.ico` |
| 276 | `IDI_SHELL_WEB_CALENDAR` | `internet.ico` |
| 279 | `IDI_SHELL_USERS_XP2` | `users.ico` |
| 281 | `IDI_SHELL_SEARCH_WINDOW` | `search.ico` |
| 289 | `IDI_SHELL_HELP_FILE` | `help.ico` |
| 291 | `IDI_SHELL_DVD_DRIVE` | `disk_drive.ico` |
| 292 | `IDI_SHELL_HYBRID_CD` | `optical_disc.ico` |
| 293 | `IDI_SHELL_UNKNOWN_DISC` | `optical_disc.ico` |
| 294 | `IDI_SHELL_CD_ROM` | `optical_disc.ico` |
| 295 | `IDI_SHELL_CD_R` | `optical_disc.ico` |
| 296 | `IDI_SHELL_CD_RW` | `optical_disc.ico` |
| 297 | `IDI_SHELL_DVD_RAM` | `optical_disc.ico` |
| 298 | `IDI_SHELL_DVD_R` | `optical_disc.ico` |
| 302 | `IDI_SHELL_OPTICAL_DISC` | `optical_disc.ico` |
| 304 | `IDI_SHELL_DVD_ROM` | `optical_disc.ico` |
| 311 | `IDI_SHELL_INTERNET_PRINTER` | `printer.ico` |
| 312 | `IDI_SHELL_JAZ_DRIVE` | `disk_drive.ico` |
| 313 | `IDI_SHELL_ZIP_DRIVE2` | `disk_drive.ico` |
| 318 | `IDI_SHELL_DVD_RW` | `optical_disc.ico` |
| 319 | `IDI_SHELL_NEW_FOLDER` | `folder.ico` |
| 320 | `IDI_SHELL_BURN_DISC2` | `optical_disc.ico` |
| 321 | `IDI_SHELL_CONTROL_PANEL_XP2` | `control.ico` |
| 322 | `IDI_SHELL_FAVORITES_SMALL` | `favorites.ico` |
| 323 | `IDI_SHELL_SEARCH_SMALL` | `search.ico` |
| 324 | `IDI_SHELL_HELP_SMALL` | `help.ico` |
| 325 | `IDI_SHELL_LOG_OFF_SMALL` | `shutdown.ico` |
| 326 | `IDI_SHELL_APP_FOLDER_SMALL` | `folder_app.ico` |
| 327 | `IDI_SHELL_RECENT_SMALL` | `recent.ico` |
| 328 | `IDI_SHELL_RUN_SMALL` | `window.ico` |
| 329 | `IDI_SHELL_POWER_OFF_SMALL` | `shutdown.ico` |
| 330 | `IDI_SHELL_CONTROL_PANEL_SMALL` | `control.ico` |
| 331 | `IDI_SHELL_EJECT_SMALL` | `eject.ico` |
| 337 | `IDI_SHELL_SEARCH_DIRECTORY` | `search.ico` |
| 338 | `IDI_SHELL_RESTRICTED2` | `restricted.ico` |
| 512 | `IDI_SHELL_WEB_BROWSER` | `internet.ico` |
| 513 | `IDI_SHELL_PROGRAMS` | `programs.ico` |
| 514 | `IDI_SHELL_CONTROLLER` | `controller.ico` |
| 515 | `IDI_SHELL_WINE` | `wine.ico` |

## 4. comctl32 / comdlg32 / user32 resources

**comctl32**

| Resource | Type | Wine file |
|---|---|---|
| `IDT_CHECK` | BITMAP | `idt_check.bmp` |
| `IDB_STD_SMALL` | BITMAP | `idb_std_small.bmp` |
| `IDB_STD_LARGE` | BITMAP | `idb_std_small.bmp` |
| `IDB_VIEW_SMALL` | BITMAP | `idb_view_small.bmp` |
| `IDB_VIEW_LARGE` | BITMAP | `idb_view_small.bmp` |
| `IDB_HIST_SMALL` | BITMAP | `idb_hist_small.bmp` |
| `IDB_HIST_LARGE` | BITMAP | `idb_hist_small.bmp` |
| `IDB_CMDLINK` | BITMAP | `idb_cmdlink.bmp` |
| `IDC_COPY` | CURSOR | `idc_copy.cur` |
| `IDC_DIVIDER` | CURSOR | `idc_divider.cur` |
| `IDC_DIVIDEROPEN` | CURSOR | `idc_divideropen.cur` |
| `IDC_MOVEBUTTON` | CURSOR | `idc_movebutton.cur` |
| `IDI_DRAGARROW` | ICON | `idi_dragarrow.ico` |
| `IDI_TT_INFO_SM` | ICON | `idi_tt_info_sm.ico` |
| `IDI_TT_WARN_SM` | ICON | `idi_tt_warn_sm.ico` |
| `IDI_TT_ERROR_SM` | ICON | `idi_tt_error_sm.ico` |
| `IDI_TT_INFO_MD` | ICON | `idi_tt_info_sm.ico` |
| `IDI_TT_WARN_MD` | ICON | `idi_tt_warn_sm.ico` |
| `IDI_TT_ERROR_MD` | ICON | `idi_tt_error_sm.ico` |

**comdlg32** (icons are looked up by *string name*, so they are matched by name; native names may differ - write explicit rules if so)

| Resource | Type | Wine file |
|---|---|---|
| `PD32_COLLATE` | ICON | `pd32_collate.ico` |
| `PD32_NOCOLLATE` | ICON | `pd32_nocollate.ico` |
| `PD32_PORTRAIT` | ICON | `pd32_portrait.ico` |
| `PD32_LANDSCAPE` | ICON | `pd32_landscape.ico` |
| `FOLDER` | ICON | `folder.ico` |
| `FOLDER2` | ICON | `folder2.ico` |
| `FLOPPY` | ICON | `floppy.ico` |
| `CDROM` | ICON | `cdrom.ico` |
| `HDISK` | ICON | `hdisk.ico` |
| `NETWORK` | ICON | `network.ico` |
| `38` | BITMAP | `fontpics.bmp` |

**user32** (first 12 of 71 entries; see `user32.rc` for all)

| Resource | Type | Wine file |
|---|---|---|
| `BEGIN` | ICON | `"",` |
| `OBM_TRTYPE` | BITMAP | `resources/obm_trtype.bmp` |
| `OBM_LFARROWI` | BITMAP | `resources/obm_lfarrowi.bmp` |
| `OBM_RGARROWI` | BITMAP | `resources/obm_rgarrowi.bmp` |
| `OBM_DNARROWI` | BITMAP | `resources/obm_dnarrowi.bmp` |
| `OBM_UPARROWI` | BITMAP | `resources/obm_uparrowi.bmp` |
| `OBM_COMBO` | BITMAP | `resources/obm_combo.bmp` |
| `OBM_MNARROW` | BITMAP | `resources/obm_mnarrow.bmp` |
| `OBM_LFARROWD` | BITMAP | `resources/obm_lfarrowd.bmp` |
| `OBM_RGARROWD` | BITMAP | `resources/obm_rgarrowd.bmp` |
| `OBM_DNARROWD` | BITMAP | `resources/obm_dnarrowd.bmp` |
| `OBM_UPARROWD` | BITMAP | `resources/obm_uparrowd.bmp` |

## 5. Registry keys Wine really reads (verified in the sources)

| Key | Value | Read by | Used for |
|---|---|---|---|
| `HKCU\Control Panel\Desktop\WindowMetrics` | `Shell Icon Size` (REG_SZ) | `shell32/iconcache.c` `get_shell_icon_size()` | size of shell icons (default 32) |
| `HKLM\Software\Microsoft\Windows\CurrentVersion\Explorer\Shell Icons` | `<index>` = `file,idx` | `shell32/iconcache.c` `SIC_LoadOverlayIcon()` | **overlay** icons only (e.g. shortcut arrow) |
| `HKCU\Software\Microsoft\Windows\CurrentVersion\ThemeManager` | `ThemeActive` `DllName` `ColorName` `SizeName` | `uxtheme/system.c` | which `.msstyles` visual style is loaded |
| `HKCU\Software\Wine` | `Version` | winecfg / ntdll | Windows version Wine reports |

The `Version` row is the standard winecfg location; it is not defined in the uploaded dlls
(it lives in ntdll/winecfg), so treat it as **(unverified against this exact build)**.

## 6. How the patcher edits a Wine DLL

1. Parse the PE (PE32 or PE32+) and its resource tree - no Win32 `UpdateResource`, so it behaves the same under Wine, Windows and in tests.
2. Replace icon/cursor **groups** (`RT_GROUP_ICON`/`RT_GROUP_CURSOR`) together with their image
   entries (`RT_ICON`/`RT_CURSOR`), renumbering image ids so nothing collides; replace bitmaps 1:1.
3. Drop image entries nothing references any more.
4. Rebuild a single `.rsrc` section **at the end of the file**, keep every other section's contents
   and virtual addresses byte-identical, fix `SizeOfImage`, `SizeOfInitializedData`, the resource
   data directory, debug-directory file pointers and (if set) the checksum. The `Wine builtin DLL`
   marker in the DOS header is preserved.
5. Re-read the result and refuse to write it unless it parses and holds the same resources.
6. Write to a temp file and rename over the original; the first time, the original is copied to
   `.wineskin-backup/`.
