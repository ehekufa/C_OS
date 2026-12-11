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

The desktop preview follows the C_OS 1.0 native layout: desktop shortcuts, a centered window, start menu, pinned taskbar icons, system tray, Settings rows, and five wallpaper presets. C_OS Gradient, a pink-to-lavender vertical gradient, is the default wallpaper; the desktop uses white windows with bold dark outlines, colorful circular controls, and a full-width taskbar. The native renderer draws the gradient procedurally; the separate 1280×720 C_OS Orbit wallpaper is embedded as RGB565. This remains a static web preview, not a live connection to the kernel. The download/build links lead to the repository's GitHub Actions page; use a virtual machine first and read the installation warning before testing an ISO.
