; Вградени картинки (генерират се от tools/gen_assets.py в build/)
section .rodata
align 16
global wallpaper_data, logo_data
wallpaper_data: incbin "wallpaper.raw"
align 16
logo_data:      incbin "logo.raw"
align 16
global icons_data
icons_data:     incbin "icons.raw"
align 16
global splash_logo_data
splash_logo_data:  incbin "splash_logo.raw"
