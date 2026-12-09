# C_OS website

A responsive, static landing page for the C_OS bare-metal OS project. It has no runtime framework or external service dependencies; all fonts and visual assets are served locally.

## Run locally

From the repository root:

```sh
python3 -m http.server 8000 --bind 0.0.0.0 --directory website
```

Then open `http://localhost:8000`.

## GitHub Pages and checks

The `Validate and deploy C_OS website` workflow checks JavaScript syntax, local asset paths, and that the website's PNG icons match the native icon atlas. It runs for website-related pushes and pull requests. Before the first deployment, set **Settings → Pages → Build and deployment → Source** to **GitHub Actions**. Successful pushes to `main` then publish `website/` to [https://ehekufa.github.io/C_OS/](https://ehekufa.github.io/C_OS/); a manual run on `main` is also supported.

The desktop preview follows the native C_OS layout: desktop shortcuts, start menu, pinned taskbar icons, system tray, Settings rows, and five wallpaper presets. The default Nightpaws skin uses a deep plum base with cyan and pink accents inspired by FurrOS's broad visual palette; its fox mascot wallpaper is original C_OS artwork, with no FurrOS logo or artwork bundled. The native 1280×720 wallpaper is also embedded as RGB565 for the desktop renderer. This remains a static web preview, not a screenshot or a live connection to the kernel. The download/build links lead to the repository's GitHub Actions page; use a virtual machine first and read the installation warning before testing an ISO.
