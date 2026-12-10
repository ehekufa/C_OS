# Native desktop CSS subset

C_OS embeds `gui/styles/desktop.css` into the native desktop build. It is not a browser engine: the existing framebuffer renderer still draws the desktop, windows, panels, icons and text. CSS only supplies cached paint values; window geometry, text layout, hit testing, input, application content and framebuffer updates remain native.

The stylesheet is parsed once during desktop startup and recompiled only when the system appearance changes. Each frame reads a fixed style record by role (constant-time lookup); it does not parse CSS, allocate memory, create a DOM or invoke a browser. Rounded surfaces and their shadows are rasterized by the existing software framebuffer backend. `box-shadow` uses a single expanded rounded pass rather than a costly per-pixel blur.

## Optional user override

A plain-text file at `/etc/desktop.css` is appended after the built-in stylesheet, so its declarations cascade over the defaults. The override is limited to 4096 bytes, loaded at desktop startup, and re-applied when the theme changes. Create it with `touch /etc/desktop.css` in Terminal, open it from Files in the native editor, save, then restart C_OS to load changes. An oversized or binary override is ignored in favor of the built-in appearance.

Example (the state-specific rules use the more-specific compound selectors):

```css
.window {
  border-radius: 16px;
  box-shadow: 6px 8px 18px rgba(8, 10, 18, 0.28);
}
.window.active {
  --background-alpha: 0.9;
  border-color: #ff8cbe;
}
.window.inactive {
  --background-alpha: 0.75;
}
.dock {
  border-radius: 24px;
}
```

## Supported subset

- Fixed role selectors: `.desktop`, `.window`, `.window.active`, `.window.inactive`, `.window-title` and its active/inactive variants, `.dock`, `.menu`, `.quick-panel`, `.widgets-panel`, `.system-card`, `.search` and its `.hover`/`.focused` variants, `.card` and its `.hover`/`.connected` variants, `.control-button` and `.active`, `.task-slot` and its `.running`/`.active` variants, `.tray` and `.active`, `.menu-item` and its `.hover`/`.selected` variants, and `.desktop-icon`.
- Grouped selectors such as `.menu, .quick-panel` are supported. Specificity for supported class selectors follows class-count then source order, including state variants. Selectors are matched to those native roles; arbitrary HTML selectors, combinators and pseudo-classes are not.
- Paint properties: `background-color` (or `background`), `color`, `border-color`, `border-width`, `border-radius`, `box-shadow`, `--background-alpha`, `--border-alpha`, `--sheen-color`, and `--sheen-alpha`.
- Lengths are integer pixels. `box-shadow` accepts `x y [blur] color`; blur is approximated by expanding the rounded shadow pass.
- Colors accept `#RGB`, `#RGBA`, `#RRGGBB`, `#RRGGBBAA`, `rgb()`, `rgba()`, a few basic names, and semantic theme variables: `var(--surface)`, `var(--surface-raised)`, `var(--surface-high)`, `var(--surface-highest)`, `var(--text)`, `var(--text-muted)`, `var(--outline)`, `var(--outline-soft)`, `var(--accent)`, `var(--accent-tint)`, `var(--on-accent)`, `var(--on-accent-tint)`, `var(--selection)`, `var(--on-selection)`, `var(--shadow)`, and `var(--error)`.
- Alpha values are `0..1`, percentages, or integer `0..255` for the `--*-alpha` properties. `rgba()` and 4/8-digit hex colors retain their alpha for background, text, border, shadow, and sheen colors. Sheen color alpha is multiplied by `--sheen-alpha` to produce the final sheen opacity.

The subset intentionally omits layout, gradients, transitions, filters, backdrop blur, images and font loading. Those would add work to the existing software renderer without helping the core visual styling contract.
