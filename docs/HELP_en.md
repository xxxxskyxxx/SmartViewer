# Smart Viewer Help

[한국어](HELP.md) · **English**

For Smart Viewer 2.1.2. Smart Viewer is a frameless, transparent viewer for images, videos, AI/PDF files and 3D files. It runs on Windows 10 / 11 (x64) and installs without administrator rights.

> **Language.** The app itself has an English interface: right-click an image (or the tray icon) and pick **English** at the top of the menu. The installer and the entries it adds to the Windows Explorer right-click menu are in Korean only. This guide shows those names in Korean with a translation.

<p align="center"><img src="img/overview.jpg" alt="Images, 3D models, a 3ds Max file and a transparent PNG open together"><br><sub>Images, 3D models (OBJ, STL), a 3ds Max file and a transparent PNG opened at once and arranged automatically. There are no window frames, and the desktop shows between the pictures.</sub></p>

> The pictures in this guide are real Smart Viewer 2.1.1 screens. The images and 3D models in them are samples made for this guide.

- [1. Installing](#1-installing)
- [2. Opening images and viewing several at once](#2-opening-images-and-viewing-several-at-once)
- [3. Viewing controls](#3-viewing-controls)
- [4. Videos](#4-videos)
- [5. AI and PDF files](#5-ai-and-pdf-files)
- [6. 3D files](#6-3d-files)
- [7. Editing and saving](#7-editing-and-saving)
- [8. Sessions and view settings](#8-sessions-and-view-settings)
- [9. Shortcuts at a glance](#9-shortcuts-at-a-glance)
- [10. FAQ](#10-faq)

## 1. Installing

1. Run `SmartViewer_Setup_2.1.2.exe`. If "Windows protected your PC" appears, click **More info → Run anyway**.
2. In the format list, choose the image formats Smart Viewer should open (JPG, PNG, BMP, GIF, TIFF, WEBP, ICO, HEIC, AVIF). Add videos (MP4, MOV, WMV, AVI), AI, PDF and 3D files if you want them.
3. If you choose **3D files**, FBX, OBJ, GLB, glTF and STL open in Smart Viewer. MAX, BLEND and SKP still open in their own program (3ds Max and so on) on double-click. To preview them, right-click the file → "Smart Viewer로 미리보기" (Preview in Smart Viewer).
4. Answer **Yes** or **No** to "Use as the default image viewer?".
5. Choose the extra options: the right-click menu, the paste shortcut (Ctrl+Shift+Alt+V), the "Send to" menu, a desktop shortcut.
6. When setup finishes, Windows Settings opens. Click **Set default** once to confirm Smart Viewer as the default viewer. Windows 10 / 11 require the user to do this last step.

Smart Viewer installs to `%LOCALAPPDATA%\Programs\Smart Viewer`. You can install over an earlier version. Settings and sessions are kept.

## 2. Opening images and viewing several at once

When you open several images at once they gather on the screen and arrange themselves. The space around the images is transparent, so the desktop shows through.

<p align="center"><img src="img/multi_view.jpg" alt="Eight images viewed together"><br><sub>Eight images opened at once. Different sizes and proportions are fitted into rows of equal height with no gaps.</sub></p>

<p align="center"><img src="img/transparent_png.jpg" alt="A transparent PNG" width="340"><br><sub>The desktop shows through the transparent parts of a PNG.</sub></p>


| To do this | Do this |
|---|---|
| Open one image | Double-click the file |
| View several together | Select several files in Explorer → Enter |
| Open many at once (more than 15) | Select the files → right-click → Send to → Smart Viewer |
| Open every image in a folder | Right-click the folder → "Smart Viewer로 폴더 이미지 모아 보기" (View the folder's images in Smart Viewer) |
| Add to what is on screen | Drag files or folders onto an open image, or press `Ctrl+O` |
| Arrange again | Press `A`, or menu → Auto-arrange |

- Auto-arrange never enlarges a small image beyond its original size.
- To stop arranging when images are added, turn off "Auto-arrange when adding" in the menu.
- To close the current images whenever you open new ones, turn on "Close current images when opening new ones".

### Pasting an image from the clipboard

- Right-click an image on a web page → **Copy image**, then press `Ctrl+V` in a Smart Viewer window. It opens as a new image.
- Press `Ctrl+Shift+Alt+V` anywhere to open the clipboard image in Smart Viewer. This works **even when Smart Viewer is not running**. (Setup option "붙여넣기 Ctrl+Shift+Alt+V".)
- You can also right-click an empty area of the desktop or a folder → **"Smart Viewer로 클립보드 이미지 붙여넣기"** (Paste clipboard image into Smart Viewer).
- Transparent areas of a PNG are kept. Image files copied in Explorer can be pasted too.
- Pasted images are kept as PNG files in `%APPDATA%\SmartViewer\Pasted`. Press `Ctrl+E` to save one somewhere else.
- Photoshop's "Paste Into" and Illustrator's "Paste on All Artboards" use the same shortcut. To keep using them, turn the setup option off or use the menu instead.

### Supported image formats

JPG, PNG, BMP, GIF (first frame), TIFF, ICO, WEBP, HEIC/HEIF, AVIF, JXR, DDS and any other format Windows can read. The rotation stored in phone photos (EXIF) is applied automatically. HEIC needs "HEIF Image Extensions" and AVIF needs "AV1 Video Extension" from the Microsoft Store.

## 3. Viewing controls

Most things are done with the mouse wheel and by dragging.

### One image

- **Wheel**: zoom in and out around the pointer (up to 3200%). Once the image is larger than the screen, the window stops at screen size and the image keeps zooming inside it.
- **Drag**: move the image. When zoomed in far, dragging moves the part you see.
- **Double-click**: switch between 100% (original size) and fit to screen.
- **← / →**: previous / next image in the same folder. After the last one it returns to the first. Hover to see the position, for example ◀ 3/27 ▶.
- **Shift+F**: full screen. The image fills the screen on a black background, keeping its proportions (small images and videos are enlarged). Press Esc or Shift+F to return to the previous position and size.

### Several images together

- **Shift+wheel**: zoom all open images together around the centre of the group. The layout is kept.
- **Shift+drag with the wheel button**: move all open images together. Without Shift, only that image moves.
- **Ctrl+wheel**: step through the images in the same folder. Up is previous, down is next, one image per notch.
- **Ctrl+drag**: move everything with the left button.

### Arranging without changing sizes

Menu → Arrange (keep current sizes). Match the sizes with Shift+wheel first, then rearrange the positions only. The on-screen order and the group's position are kept.

- **Vertical** `Ctrl+Shift+V`: one column, top to bottom
- **Horizontal** `Ctrl+Shift+H`: one row, left to right
- **Grid** `Ctrl+Shift+G`: a grid sized to the screen's proportions

Because sizes are kept, a long row or column runs off the screen. Shrink the group with Shift+wheel and arrange again. `A` (Auto-arrange) also resizes everything to fit the screen.

### Arranging as placed (2.1.2)

Menu → Arrange (keep current sizes) → **Arrange as placed** `Ctrl+Shift+Alt+X`

Use it after you have moved and resized the images by hand into roughly the shape you want. Vertical, Horizontal and Grid build a new layout; this command **reads the layout as it is** and only straightens it.

- Sizes are not changed.
- Rows, columns, and shapes such as small images stacked beside a big one are kept.
- Overlaps are removed, the gaps between images are made equal, and each row or column is centered.
- The group stays where it was. If it fits on the screen, it is moved so that it does not run off the screen.

If the images are piled on top of each other so that no rows or columns can be read, they are lined up in the direction they are spread the most. An image shown in full screen is left alone.

## 4. Videos

MP4, M4V, MOV, WMV and AVI videos float without a frame, just like images. Zoom, full screen, auto-arrange and sessions all work, and you can mix videos with images.

| To do this | Do this |
|---|---|
| Play / pause | Click the video, or press `Space` |
| Jump to a position | Click or drag the bar that appears at the bottom when you hover |
| Back / forward 5 seconds | `Shift+←` / `Shift+→` |
| Step one frame | `,` / `.` |
| Volume / mute | `↑` / `↓` · `M` |
| Playback speed (0.25× to 2×) | `[` / `]` |
| Save the current frame | Menu → Save current frame as image (PNG, JPG and others), or `Ctrl+C` to copy |

- Loop is on by default. Turn it off under menu → Video playback.
- With several videos open, **only the one you clicked last plays sound.**
- ← / → also move to the previous / next file in the folder for videos.
- Sessions store each video's playback position.
- MKV and WebM are not supported.

### Subtitles

- If a **subtitle file with the same name** is in the video's folder (for example `movie.mp4` → `movie.smi`, `movie.srt`, `movie.ko.srt`), it loads automatically and shows at the bottom. When there are several, Korean is chosen first.
- Formats: SMI (SAMI), SRT, VTT, ASS/SSA. Text encoding (UTF-8, UTF-16, Korean ANSI) is detected automatically.
- Right-click → **Subtitles** → **Show subtitles / Subtitles off**, or press `S`.
- To use another file, choose **Load subtitles…** or drag the subtitle file onto the video.
- If the timing is off, use **Sync: subtitles 0.5 s earlier / later**.

## 5. AI and PDF files

Illustrator (.ai) and PDF files open like images. They are vector files, so zooming redraws them at that scale and they stay sharp. Illustrator does not need to be installed.

<p align="center"><img src="img/pdf_view.jpg" alt="A PDF file" width="420"><br><sub>A PDF file. ← / → turn the pages.</sub></p>


| To do this | Do this |
|---|---|
| Open | Right-click the file → "Smart Viewer로 보기" (View in Smart Viewer), or drag it onto an open image |
| Turn pages (artboards) | `←` / `→`. After the last page it moves to the next file in the folder. The zoom level is kept and the new page starts at the top |
| Transparent ↔ white background | `B`, or menu → Transparent background. AI files start transparent, PDF files start white |
| Save a PNG at any resolution | Set the width and height in `Ctrl+E`. The page is drawn at that size, so it does not blur |

- AI files saved with "Create PDF Compatible File" turned off, and very old AI files (Illustrator 8 and earlier), do not open. Save them again with that option on.
- Password-protected PDF files cannot be opened.
- Sizes use 1 pt = 1 px, the same as Illustrator.

## 6. 3D files

### 3ds Max, Blender and SketchUp files (MAX, BLEND, SKP)

<p align="center"><img src="img/max_thumbnail.jpg" alt="A 3ds Max file preview" width="380"><br><sub>The thumbnail of a .max file, with the version and the Open in 3ds Max button at the bottom right (shown here with the Korean interface).</sub></p>


- Smart Viewer shows the **thumbnail stored in the file**. 3ds Max stores the viewport as it was when the file was saved.
- The **black badge at the bottom right** shows the version, for example 3ds Max 2027, Blender 4.2, SketchUp 2024.
- A .max file has an **[Open in 3ds Max]** button above the badge (also in the right-click menu). It looks for the 3ds Max version that saved the file, and uses a newer one if that is missing. If only older versions are installed, it warns you first that the file may not open.
- A file without a thumbnail shows a blank board with "no thumbnail". Compressed .blend files cannot be previewed.

### 3D models (FBX, OBJ, GLB, glTF, STL)

<p align="center"><img src="img/model_views.jpg" alt="Three views of a 3D model"><br><sub>The same OBJ model, rotated. From the left: studio background, <code>W</code> wireframe on top, <code>B</code> transparent background.</sub></p>

<p align="center"><img src="img/model_stl.jpg" alt="An STL model" width="460"><br><sub>An STL model on a transparent background.</sub></p>


- These are drawn in real 3D. **Drag to rotate**, wheel to zoom. To move the window, drag with the wheel button or `Alt`+drag.
- **Double-click** to return to the starting view. Right-click → **3D view** for front, side and top views.
- `W` shows the wireframe on top. `B` switches between a transparent and a studio background.
- Material colours and the base texture are shown. Texture files are looked for in the model's folder (or at their original path).
- Saving (`Ctrl+E`) and printing (`Ctrl+P`) use the view you see.
- Above 3 million triangles, only the first part is shown. Draco-compressed glTF is not supported.

### Safeguards for files you receive (2.1.1)

- If a texture path inside a model points to a **different server** (`\\server\...`) from the one the model is on, that texture is not opened. The model is shown without it. Windows sends your login information to a server as soon as such a path is opened.
- Malformed glTF / GLB files (a buffer shorter than declared, or indices out of range) are not opened.

## 7. Editing and saving

No edit changes the original file. Saving always creates a new file, with the rotation and flip you see on screen.

| Feature | How | Notes |
|---|---|---|
| Rotate | `R` 90° right, `L` 90° left, 180° in the menu | Keeps the centre in place |
| Flip | `H` horizontal, `V` vertical | Menu → Reset orientation |
| Convert format | Menu → Convert format → PNG / JPG / BMP / TIFF / GIF / ICO | ICO holds sizes from 16 to 256 px in one file |
| Save at a chosen size | `Ctrl+E` | Width, height, scale (%), keep proportions, JPG quality |
| Reduce file size | `Ctrl+Q` | Same pixel size, compression only |
| Copy | `Ctrl+C` | Paste into other programs. PNG transparency is kept |

### Reduce file size (Ctrl+Q)

1. Choose the method. JPG adjusts quality (best for photos). PNG 8-bit adjusts the number of colours and keeps transparency. PNG lossless does not change quality.
2. Move the slider. The estimated size and the reduction from the original update at once.
3. You can also click a value in the size table below.
4. The image window previews the compressed quality, so you can judge the loss before saving.
5. Click "Save…". The setting is added to the file name, for example `_q80`, so it differs from the original.

### Rename (F2)

1. Right-click → Rename, or press `F2`.
2. Type the new name (for example `joycg`). The extension is kept.
3. One image becomes `joycg`. With several images open they become `joycg001`, `joycg002` and so on, in on-screen order (top to bottom, left to right).
4. Check the new names in the preview list and click "Rename". If a file with the same name already exists, nothing is renamed and you are told.

### Print (Ctrl+P)

1. Press `Ctrl+P` on an image, or right-click → **Print…**. A paper preview appears on the right and follows every change.
2. Choose the **printer**. Paper size and quality are under **Paper & printer settings…**. **Orientation** is automatic (follows the image), portrait or landscape.
3. **Size** for one image: **Fit to paper** makes it as large as the margins allow. **Exact size** takes a width or height in mm. Proportions are kept, and you are warned if it is larger than the paper.
4. **Layout** for several images: **As arranged, on one page** prints the on-screen arrangement on a single page. **One image per page** prints each image on its own page; use ◀ ▶ under the preview to look through the pages.
5. Set the **margins** (mm) and **copies**, then click **Print**.

Transparent areas print white, and rotation and flip are applied. AI and PDF files are redrawn at print resolution. A video prints its current frame. To save a PDF file, choose the **Microsoft Print to PDF** printer.

## 8. Sessions and view settings

A session (.svs file) stores a layout of images so you can open it again later. It stores each image's position, size, rotation, flip and opacity.

- **Save**: `Ctrl+S`, or menu → Session → Save current state
- **Open**: `Ctrl+L`, menu → Session → Recent sessions, or double-click a .svs file
- **Restore last session**: the layout is saved automatically when the program closes. Choose "Restore last session" in the menu or the tray menu.
- **Sessions that open files on another server (2.1.1)**: if a session you received tries to open files on a different server (`\\server\...`) from the one the session file is on, Smart Viewer shows the server name and asks whether to continue. Click **OK** only if you trust the session. Sessions saved in the default location (`%APPDATA%\SmartViewer`) and network drives mapped to a drive letter (`Z:\...`) are not asked about.

### View settings

- **Always on top**: on by default, so images stay above other programs. Press `T` to switch.
- **Taskbar icon**: while images are open, a Smart Viewer icon appears on the taskbar. If always on top is off and the images are behind other windows, click the icon to bring them all to the front.
- **Right-click the icon**: Bring all images to front / Turn always on top on or off / Auto-arrange / Open images / Close all. Hovering over the icon shows a preview of the layout with [Front] [On top] [Arrange] buttons.
- **Ctrl+Alt+Space**: brings all images to the front from any program.
- **Opacity**: `Alt+wheel`, or menu → Opacity (100 / 90 / 75 / 50 / 30%). Useful for working over a reference.
- **Tray icon**: click the small Smart Viewer icon in the notification area to bring all images to the front. Right-click it for open, session and exit commands.
- **Language**: choose 한국어 / English at the top of the right-click menu (or the tray menu). Menus, notifications and dialogs switch to that language, and the choice is remembered.

Sessions and settings are stored in `%APPDATA%\SmartViewer\` (`settings.ini`, `last.svs`, `Sessions\*.svs`).

### Updates (2.1.2)

When it starts, Smart Viewer checks **once a day** whether a new version has been released. If there is one, you get a taskbar notification and the **Updates** item in the menu changes to "Updates — new version available".

Menu → Updates

- **Install the new version…**: shown only when there is a new version. It asks once, then downloads the installer and runs it. The open windows are closed when the installation starts. Settings and sessions are kept.
- **Check for updates now**: checks right away and tells you the result.
- **Check automatically once a day**: untick it to stop the automatic check.

Nothing is installed without asking. The downloaded installer is run only if its size and SHA-256 match what GitHub reports; otherwise it is not run and you are asked whether to open the download page. The check contacts GitHub only (`api.github.com`, `github.com`) and sends no information about you or the files you opened.

Versions up to 2.1.1 do not have this feature, so 2.1.2 itself has to be downloaded from the [download page](https://github.com/xxxxskyxxx/SmartViewer/releases/latest) and installed by hand.

## 9. Shortcuts at a glance

The same list is in the right-click menu → **Shortcuts**.

| Type | Key / action | What it does |
|---|---|---|
| Mouse | Wheel | Zoom around the pointer |
| Mouse | Shift + wheel | Zoom all images together (around the group's centre) |
| Mouse | Shift + wheel-button drag | Move all images together |
| Mouse | Wheel-button drag | Move this image only |
| Mouse | Ctrl + wheel | Up: previous image / down: next image |
| Mouse | Alt + wheel | Opacity |
| Mouse | Drag / Ctrl + drag | Move the image / move everything |
| Mouse | Double-click | 100% ↔ fit to screen |
| Mouse | Back / forward buttons | Previous / next image in the folder |
| Mouse | Drag (3D model) | Rotate (double-click: starting view) |
| Keyboard | ← / → (PgUp / PgDn) | Previous / next image in the folder |
| Keyboard | Home / End | First / last image in the folder |
| Keyboard | Shift + F (F11) | Enter / leave full screen |
| Keyboard | + / − | Zoom this image |
| Keyboard | Ctrl + (+ / −) | Zoom all images together |
| Keyboard | 1 or Ctrl + 0 / F | 100% / fit to screen |
| Keyboard | R / L | Rotate 90° right / left |
| Keyboard | H / V | Flip horizontally / vertically |
| Keyboard | A / T | Auto-arrange / always on top on or off |
| Keyboard | Ctrl + Shift + V / H / G | Vertical / horizontal / grid arrange (keep current sizes) |
| Keyboard | Ctrl + Shift + Alt + X | Arrange as placed (keeps sizes and layout, evens the gaps) |
| Keyboard | Ctrl + arrow keys | Move 1 px (Ctrl+Shift: 10 px) |
| Keyboard | Ctrl + O / Ctrl + C | Add images / copy |
| Keyboard | Ctrl + E / Ctrl + Q | Save with size and format / reduce file size |
| Keyboard | Ctrl + P | Print (one image: set the size / several: as arranged) |
| Keyboard | Ctrl + V | Paste the clipboard image |
| Keyboard | Ctrl + S / Ctrl + L | Save / open a session |
| Keyboard | F2 | Rename (several images get 001, 002 …) |
| Keyboard | S | Subtitles on ↔ off |
| Keyboard | W (3D model) | Show the wireframe on top |
| Keyboard | B | Transparent ↔ white background (AI, PDF) / studio (3D) |
| Keyboard | Esc | Close (in full screen: leave full screen) |
| Keyboard | Ctrl + W / Ctrl + Shift + W | Close / close all |
| Keyboard | F1 | Help |
| Anywhere | Ctrl + Alt + Space | Bring all images to the front |
| Anywhere | Ctrl + Shift + Alt + V | Open the clipboard image in Smart Viewer (even when it is not running) |
| Taskbar | Click the icon | Bring images hidden behind other windows to the front |
| Taskbar | Right-click the icon | Always on top on or off, auto-arrange, open images, close all |

Video shortcuts (Space, Shift+←/→, `,` `.`, ↑/↓, M, `[` `]`) are in the table in [section 4](#4-videos).

## 10. FAQ

| Problem | Solution |
|---|---|
| "Windows protected your PC" appears during setup | The program has no digital signature. Click More info → Run anyway. |
| Double-clicking still opens another viewer | Menu → "Set as default viewer…" → click Set default in Windows Settings. |
| HEIC (iPhone photos) does not open | Install "HEIF Image Extensions" from the Microsoft Store. AVIF needs "AV1 Video Extension". |
| A video does not open, or a codec error appears | HEVC (H.265) videos, such as those from an iPhone, need "HEVC Video Extensions" from the Microsoft Store. Windows N / KN editions need the "Media Feature Pack". |
| Only one of several videos plays sound | This is intended. Click the video you want to hear. |
| I want to close everything at once | `Ctrl+Shift+W`, or menu → Close all |
| Images hide behind other windows | Click the Smart Viewer icon on the taskbar, or press `Ctrl+Alt+Space`. To keep them on top, right-click the icon → Turn always on top on (or press `T`). |
| Closing an image closed the program | Closing the last image exits the program. The layout is saved automatically, so "Restore last session" brings it back. |
| An animated GIF does not move | Only the first frame is shown for now. |
| The wheel does nothing | In Windows Settings → Bluetooth & devices → Mouse, turn on "Scroll inactive windows when hovering over them". Or click the image once, then use the wheel. |
| A 3D model's textures are missing | Put the texture files in the model's folder. Since 2.1.1, textures on another server (`\\server\...`) are not opened. |
| Opening a session asks about "files from the network locations below" | The session wants to open files on another server. Click OK if you made the session yourself, Cancel if you do not know where it came from. |
| A glTF that used to open no longer opens | Since 2.1.1, malformed glTF files are not opened. Export the file again from the program that made it. |
| I want to uninstall | Windows Settings → Apps → Smart Viewer → Uninstall. At the end it asks whether to delete your saved sessions too. |
