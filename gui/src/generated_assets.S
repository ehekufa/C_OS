.section .rodata
.balign 4

.macro embed_png symbol, path
    .global \symbol\()_start
    .global \symbol\()_end
    .type \symbol\()_start, @object
\symbol\()_start:
    .incbin "\path"
\symbol\()_end:
    .size \symbol\()_start, \symbol\()_end - \symbol\()_start
    .balign 4
.endm

embed_png cos_asset_wallpaper, gui/assets/runtime/wallpaper_windows_11.png
embed_png cos_asset_start_icon, gui/assets/runtime/icons/icon_start.png
embed_png cos_asset_material_you_icon, gui/assets/runtime/icons/icon_material_you.png
embed_png cos_asset_files_icon, gui/assets/runtime/icons/icon_files.png
embed_png cos_asset_browser_icon, gui/assets/runtime/icons/icon_browser.png
embed_png cos_asset_browser_icon_76, gui/assets/runtime/icons/icon_browser_76.png
embed_png cos_asset_browser_icon_24, gui/assets/runtime/icons/icon_browser_24.png
embed_png cos_asset_browser_icon_18, gui/assets/runtime/icons/icon_browser_18.png
embed_png cos_asset_music_icon, gui/assets/runtime/icons/icon_music.png
embed_png cos_asset_editor_icon, gui/assets/runtime/icons/icon_editor.png
embed_png cos_asset_app_center_icon, gui/assets/runtime/icons/icon_app_center.png
embed_png cos_asset_settings_icon, gui/assets/runtime/icons/icon_settings.png
embed_png cos_asset_terminal_icon, gui/assets/runtime/icons/icon_terminal.png
embed_png cos_asset_monitor_icon, gui/assets/runtime/icons/icon_monitor.png

.section .note.GNU-stack,"",@progbits
