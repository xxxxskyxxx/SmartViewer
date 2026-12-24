# Smart Viewer 2.1.2

[한국어](README.md) · **English**

<p align="center"><img src="docs/img/overview.jpg" alt="Images, 3D models, a 3ds Max file and a transparent PNG open together"><br><sub>A real screen: images, 3D models (OBJ, STL), a 3ds Max file and a transparent PNG opened at once and arranged automatically. No window frames — only the pictures float over the desktop.</sub></p>


A frameless, transparent viewer for images, videos, AI/PDF files and 3D files (Windows 10 / 11, x64)

- **Help**: [docs/HELP_en.md](docs/HELP_en.md) — from installing to shortcuts and the FAQ
- **Download**: `SmartViewer_<version>.zip` (installer + user manual PDF) from [Releases](https://github.com/xxxxskyxxx/SmartViewer/releases)
- **What changed**: [docs/RELEASE_NOTES_v2.1.2.md](docs/RELEASE_NOTES_v2.1.2.md) and the full history in [docs/CHANGELOG.md](docs/CHANGELOG.md) (both in Korean)

The app has an English interface: right-click an image and pick **English** at the top of the menu. The installer, the Explorer right-click entries it adds, and the bundled PDF manual are in Korean only.

<p align="center"><img src="docs/img/multi_view.jpg" alt="Eight images viewed together"><br><sub>Eight images opened at once. Different sizes and proportions are fitted into rows of equal height with no gaps.</sub></p>

<p align="center"><img src="docs/img/model_views.jpg" alt="Three views of a 3D model"><br><sub>The same OBJ model, rotated. From the left: studio background, <code>W</code> wireframe on top, <code>B</code> transparent background.</sub></p>

## Installing
Run `SmartViewer_Setup_2.1.2.exe` → check the list of image formats → **choose whether to make it the default viewer** → install.
It installs for the current user without administrator rights (`%LOCALAPPDATA%\Programs\Smart Viewer`).

> The program is not signed. If SmartScreen warns you, click **More info → Run anyway**.
> Windows 10 / 11 do not let an app change the default app by itself, so setup ends by opening
> Windows Settings, where you click **Set default** once to confirm.

## Features
| Feature | How |
|---|---|
| View several images together | Select several files in Explorer → Enter / right-click → Send to → Smart Viewer / right-click a folder → "Smart Viewer로 폴더 이미지 모아 보기" (View the folder's images in Smart Viewer) |
| Add images | Drag files or folders onto an open image, or Ctrl+O |
| Auto-arrange | Automatic when adding (can be turned off), `A` key |
| Browse the folder | ← / → (PgUp/PgDn, mouse back/forward buttons, **Ctrl+wheel** — up is previous, down is next, one image per notch), Home/End for first/last. Sorted by name like Explorer, wraps around at the end, reads the next image ahead. Shows the position (3/27) |
| Full screen | Shift+F (or F11, Alt+Enter) — the whole monitor on a black background, filling the screen while keeping proportions (small images and videos are enlarged, double-click for 100% ↔ fit). Wheel zoom, drag and ←/→ work as usual. Esc or Shift+F returns to the previous position and size |
| Several images together | **Shift+wheel** zooms every visible image around the centre of the group (Ctrl++ / Ctrl+− do the same). **Shift+drag with the wheel button** moves all images together (wheel-button drag alone moves one image) |
| Arrange keeping sizes | Ctrl+Shift+V vertical / Ctrl+Shift+H horizontal / Ctrl+Shift+G grid — keeps the sizes you set with Shift+wheel and arranges positions only (on-screen order is kept) |
| Arrange as placed (2.1.2) | Ctrl+Shift+Alt+X — keeps the layout you made by hand (rows, columns, small images stacked beside a big one) and every size, and only removes overlaps and evens out the gaps and lines |
| Move | Drag (Ctrl+drag moves all images), Ctrl+arrow keys 1 px / Ctrl+Shift 10 px |
| Transparent background | Everything outside the image is fully transparent — the desktop shows through transparent parts of a PNG too |
| Always on top | On by default, `T` to switch |
| Bring back to front (taskbar) | While images are open, a Smart Viewer icon appears on the taskbar. **Click** brings every image hidden behind other windows to the front. **Right-click** offers Bring all images to front / Turn always on top on (or off) / Auto-arrange / Open images / Close all. **Hover** shows a preview of the layout with [Front][On top][Arrange] buttons. **Ctrl+Alt+Space** brings all images to the front from anywhere |
| Size | Wheel (zoom around the pointer, up to 3200%). Beyond screen size the window stays on the screen and the image zooms inside it; drag to move. 25–300%, fit to screen, double-click for 100% ↔ fit |
| Rotate | `R` 90° right, `L` 90° left, 180°, `H`/`V` flip |
| Convert format | PNG · JPG · BMP · TIFF · GIF · ICO (multi-size 16–256), save at a chosen size (Ctrl+E) |
| Paste | Copy an image on the web (right-click → Copy image), then press **Ctrl+V** in a Smart Viewer window. **Ctrl+Shift+Alt+V** works anywhere — it starts Smart Viewer if it is not running (setup option, a Start menu shortcut key). Or right-click an empty area of the desktop or a folder → "Smart Viewer로 클립보드 이미지 붙여넣기" (Paste clipboard image into Smart Viewer). PNG transparency is kept, and files copied in Explorer work too. Pasted images are kept as PNG in `%APPDATA%\SmartViewer\Pasted` (Ctrl+E saves one elsewhere) |
| Print | Ctrl+P / right-click → Print. Paper preview on the right. One image: **Fit to paper** or **Exact size (width or height in mm, proportions kept)**. Several images: **As arranged, on one page** or **One image per page**. Printer and paper settings, orientation (auto/portrait/landscape), margins, copies. Transparent areas print white; AI and PDF are redrawn at print resolution |
| Reduce file size | Ctrl+Q — same pixel size, compression only. JPG quality / PNG 8-bit colour count / PNG lossless. The estimated size and reduction update as you move the slider, with a size table per step and a live quality preview in the image window |
| Videos | MP4 · M4V · MOV · WMV · AVI (not MKV or WebM). Click/Space to play and pause, the bottom bar to seek, Shift+←/→ 5 seconds, `,` `.` one frame, ↑/↓ volume, M mute, `[` `]` speed, loop on by default. With several videos open only the last one clicked plays sound. Save the current frame as PNG/JPG |
| AI · PDF | Illustrator (.ai, saved PDF-compatible) and PDF files. Zooming redraws at that scale, so they stay sharp. ←/→ turns pages (artboards) and then moves to the next file (zoom is kept, the new page starts at the top), B switches transparent ↔ white background, Ctrl+E saves a PNG at any resolution |
| 3D file previews | **3ds Max (.max) · Blender (.blend) · SketchUp (.skp)**: shows the thumbnail stored in the file, with the version on a black badge at the bottom right (for example 3ds Max 2027). A .max file has an **[Open in 3ds Max]** button — it finds the 3ds Max version that saved the file (or a newer one) and starts it. Without a thumbnail, a blank board with "no thumbnail" is shown |
| 3D models | **FBX · OBJ · GLB · glTF · STL** in real 3D: drag to rotate, wheel to zoom, double-click for the starting view, W wireframe, B transparent ↔ studio background, front/side/top views. Material colours and the base texture are shown. Saving and printing use the current view |
| Subtitles | A subtitle file with the same name in the video's folder (.smi · .srt · .vtt · .ass; Korean first, e.g. movie.ko.srt) loads automatically. Menu → Subtitles: show/hide (S key), load, sync ±0.5 s. You can also drag a subtitle file onto the video. UTF-8 · UTF-16 · CP949 are detected automatically |
| Opacity | Alt+wheel, menu 100/90/75/50/30% |
| Sessions | Ctrl+S save / Ctrl+L open / recent sessions / the last session is saved automatically on exit. Double-click a `.svs` file to restore it |
| Updates (2.1.2) | Checks for a new version once a day and tells you; Menu → Updates → Install the new version downloads and installs it. Nothing is installed without asking, and the download is run only if its SHA-256 matches. Can be turned off in the menu |
| Protection for received files (2.1.1) | If a texture path inside a 3D model, or a file in a session, points to a **different server** (`\\server\...`), it is not opened or you are asked first. Malformed glTF files are not opened |
| Rename | F2 / menu — one image takes the name you type; several become `name001`, `name002`… (on-screen order, extension kept, preview, stops and rolls back on a name clash) |
| Language | Choose 한국어 / English at the top of the right-click or tray menu (remembered) |
| Other | Ctrl+C copy (including transparent PNG), open file location, Esc to close, F1 help |

Every option and the **Shortcuts** list are in the **right-click menu** on an image (dark grey theme, Windows 10 1809+/11) and in the tray icon menu.

### Supported formats
JPG, PNG, BMP, GIF (first frame), TIFF, ICO, WEBP, HEIC/HEIF, AVIF, JXR, DDS and more. Anything the Windows Imaging Component can read will open.
HEIC needs *HEIF Image Extensions* and AVIF needs *AV1 Video Extension* from the Microsoft Store. The EXIF rotation of phone photos is applied automatically.

### Where data is stored
`%APPDATA%\SmartViewer\` — `settings.ini`, `last.svs` (the last session), `Sessions\*.svs`

## For developers

To continue development, read **`docs/HANDOFF.md`** (structure, build, tests, release, cautions) and `docs/CHANGELOG.md` (changes and requests per version). Both are in Korean.

Build on Windows with Visual Studio (Desktop development with C++) and Python 3. Building the installer also needs NSIS 3 (`makensis` on PATH, or a portable copy under `tools\nsis\`).

```bat
scripts\build_msvc.bat                                               :: → build\msvc\SmartViewer.exe
scripts\test_msvc.bat                                                :: thumbnail, subtitle and 3D tests
powershell -ExecutionPolicy Bypass -File scripts\build_release.ps1   :: → dist\SmartViewer_<version>.zip
```

The Linux MinGW cross build used up to 2.1.0 (`scripts/build_release.sh`, `tests/run_tests.sh`) is still in the repository, but it has not been run since 2.1.1.

### Structure
- `src/main.cpp` — windows, menus, auto-arrange (justified layout with optimal row breaks), sessions, single instance (IPC batch open), tray
- `src/image.cpp` — WIC decoding, EXIF orientation, rotate/flip, high-quality scaling, encoding (including ICO)
- `src/dialog.cpp` — the save dialog with size and format
- `src/vector.cpp` — AI/PDF rendering (PDFium; pdfium.dll is loaded only when needed)
- `third_party/ufbx` — ufbx (MIT), `third_party/cgltf` — cgltf (MIT)
- `third_party/pdfium` — PDFium build 8193 (bblanchon/pdfium-binaries; licenses in the licenses folder)
- `src/video.cpp` — video playback (Media Foundation Media Engine in frame-server mode + D3D11 hardware decoding; mfplat is loaded only when needed)
- `src/compress.cpp` — reduce file size (compression, size estimates, quality preview, background thread)
- `src/thumb3d.cpp`, `thumb3d_core.h` — .max (OLE thumbnail and version), .blend and .skp previews, finding and starting 3ds Max
- `src/model3d.cpp`, `model3d.h` — FBX/OBJ (ufbx), glTF/GLB (cgltf) and STL loaders, and a multi-threaded software renderer
- `src/subtitle.cpp`, `subtitle_core.h` — SAMI/SRT/VTT/ASS parsing, encoding detection, automatic lookup
- `src/print.cpp` — printing (printer and paper settings, live paper preview, fit or mm size, several images on one page or one per page)
- `src/lang.cpp` — the Korean / English UI string table (generated from `en.py` by `tools/i18n/gen_lang.py`)
- `src/json.cpp` — reading and writing sessions (.svs, JSON)
- `installer/SmartViewer.nsi` — the installer (format selection and default-viewer pages, file associations, uninstall)
- `icon/SmartViewer_icon_source.png` — the icon source (a cat with a magnifying glass)

---
Made by 하늘이고싶다 · joycg@naver.com
