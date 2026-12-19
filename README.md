# Msstyle Editor XP (native)

Editor for **Windows XP visual styles** (`.msstyles`: Luna and similar). It is a plain Win32 program written in C++:
no .NET, no browser, no extra DLLs. It is linked statically, so one `.exe` runs on Windows XP to 11 and under
**Wine / Winlator** (use the `x86` build in Winlator, it works with both the 32- and 64-bit Wine containers).

## Build the exe on GitHub (no local setup)
1. Create a repository and push this folder to it.
2. Open the **Actions** tab. The *Build Windows exe* workflow runs by itself (or press *Run workflow*).
3. When it is green, open the run and download the artifact **MsstyleEditorXP-windows**. It holds
   `MsstyleEditorXP-x86.exe` and `MsstyleEditorXP-x64.exe`. The core logic tests run first; the build stops if they fail.
4. Publishing a GitHub *Release* attaches both exe files to it automatically.

Local build (Linux/MSYS2 with MinGW-w64): `make test`, `make win32`, `make win64`.

## Using it
* **File > Open** (or drag a `.msstyles` onto the window). *Open sample theme* loads a built-in example.
  Always work on a **copy** of `C:\Windows\Resources\Themes\Luna\Luna.msstyles`.
* Pick the style file (one per colour scheme) in the box top left, then a class/part/state in the tree.
* **Right panel** lists every property of the selected element. Double-click a row (or *Edit / colour...*):
  colours open the colour picker, other values a text box. *Add property* offers all colour and image properties.
  The *Colour* column shows each colour live. *Add/Delete section* creates or removes elements and states.
* **Colour picker**: hexagonal palette (angle = hue, distance = saturation, slider = brightness), a grey strip,
  48 preset colours (Luna, Olive, Silver, Royale, Ubuntu, dark-mode, basic colours), hex box and R/G/B boxes.
* **Edit > Recolour whole theme**: presets (hue shifts, silver, muted, vivid, dark, light) or manual hue /
  saturation / lightness sliders, applied to every colour value and optionally every bitmap.
  **Edit > Replace one colour everywhere** swaps an exact colour in all values and images.
* **Images** tab: preview, export to `.bmp`, replace from a `.bmp`. **Source text** tab: edit the raw INI.
* **File > Save as** writes `name-edited.msstyles` (checked by re-reading it first). Ctrl+Z / Ctrl+Y undo and redo.

Unsigned styles load on XP only after patching `uxtheme.dll` (e.g. UxTheme Multi-Patcher). Keep the original file.

## What is verified, and what is not
* The core (PE resource reader/writer, INI, BMP, recolouring, hexagon maths) is covered by unit tests
  (`tests/core_test.cpp`, run with address/undefined-behaviour sanitizers) including a fuzz loop on damaged files.
* The Win32 window code was written without access to a Windows compiler. It was syntax-checked only, so the
  first CI run may need a small fix. If the build fails, copy the error lines from the Actions log.
* Not tested against a real `Luna.msstyles` yet. Image lookup (INI file name to resource name) is tolerant but unproven.
* The previews are approximations drawn by the editor (fills, borders, bitmap frames with sizing margins and
  transparency key). The old web version's full-window scenes are not included.
* XP format only (INI + BMP). Vista and later `.msstyles` are rejected with a message. Compressed BMPs and PNG
  previews are not supported; replaced images are stored as 32-bit BMP. UIFILE resources are kept untouched.
