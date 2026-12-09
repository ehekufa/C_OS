# C_OS website

A responsive, static landing page for the C_OS bare-metal OS project. It has no runtime framework or external service dependencies; all fonts and visual assets are served locally.

## Run locally

From the repository root:

```sh
python3 -m http.server 8000 --bind 0.0.0.0 --directory website
```

Then open `http://localhost:8000`.

The desktop preview follows the native C_OS layout: the same Orbit wallpaper, desktop shortcuts, start menu, pinned taskbar icons, system tray, and Settings rows. It reuses the native PNG icons and the wallpaper palette values from `gui/src/desktop.cpp`. It remains a static web preview, not a screenshot or a live connection to the kernel. The download/build links lead to the repository's GitHub Actions page; use a virtual machine first and read the installation warning before testing an ISO.
