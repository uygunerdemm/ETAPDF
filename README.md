# ETAPDF

[Türkçe](README.tr.md) · Version 1.0.0 · [GPL-3.0-only](LICENSE)

I built ETAPDF for teachers who had to plug a keyboard into an interactive whiteboard just to exit full screen. The toolbar stays visible, so you can leave full screen, change pages or zoom with a tap.

ETAPDF is an independent project for Pardus ETAP and Debian. The interface is in Turkish.

## Using ETAPDF in class

- Tap **PDF Aç** to open a document. Use **←**, **→** or **↓** to move the toolbar to the left, right or bottom edge.
- Tap the page counter to enter a page number on the numeric keypad.
- Use **+** and **−** to zoom, **Sığdır** to fit the page and **Genişlik** to fit the width. **Kilitle** locks scrolling.
- Tap **Ara** to search and step through highlighted matches. Scans need a text layer. The **Klavye** button opens ETA Klavye if installed.
- Tap **Döndür** to rotate one page or all pages in 90° steps. **Tamam** keeps the changes for the current session. **X** cancels changes made since the dialog opened.

**Saving rotations** requires qpdf. Save a separate copy to preserve the original. If you explicitly confirm overwriting an existing file, ETAPDF replaces it. After a successful save, the saved document opens at the same page and zoom level.

## Build from source

Run these commands from the project root on Pardus ETAP or Debian.

```bash
sudo apt install build-essential cmake pkg-config qt6-base-dev libpoppler-qt6-dev qpdf
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
./build/etapdf
```

The application uses C++17, Qt 6 Widgets, Qt Concurrent and Poppler Qt6. ETA Klavye is optional. To open a file directly, run `./build/etapdf "lesson.pdf"`.

## Feedback

When reporting a problem, include the ETAPDF version, operating system, screen resolution, input method and steps to reproduce it. Remove student information from screenshots and sample documents.

## Developer and license

Erdem Uygun ([@uygunerdemm](https://github.com/uygunerdemm)). Developed with AI assistance.

Licensed under the [GNU General Public License, version 3 only](LICENSE).
