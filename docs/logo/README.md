# Logo

The Hotel Luigi logo: the name in angular capitals, with the H drawn as the hotel's front door. The H alone is the icon. Flat shapes only: no outline, shadow or gradient, and only the H has color.

| Color | On dark | On white |
|---|---|---|
| The H | #ffae2e | #d97f00 |
| Its door | #3fb4ff | #1787dc |
| The other letters | #f4f6fb | #0b0f1a |
| The icon's tile | #062647 | |

| File | Use |
|---|---|
| `hotel-luigi-lockup.svg` | The name, for dark backgrounds |
| `hotel-luigi-lockup-on-light.svg` | The name, for white and pale backgrounds |
| `hotel-luigi-lockup-white.svg`, `hotel-luigi-lockup-black.svg` | The name in one color, for busy backgrounds and printing |
| `hotel-luigi-icon.svg` | The app icon: the H on a dark blue tile |
| `hotel-luigi-icon-small.svg` | The app icon at 32 px and below: a larger, simpler H |
| `hotel-luigi-mark.svg` | The H alone, on a transparent background |
| `hotel-luigi.png` | `hotel-luigi-icon.svg` at 1024 px, for the Discord application: its app icon, and its Rich Presence art asset `hotel-luigi` (the upload takes the key from the file name) |

`launcher/ui/img/icon.png` (256 px), `launcher/ui/img/icon.bmp` (128 px, 32 bit: the window's icon) and `launcher/win32/launcher.ico` (16 to 256 px) are exported from the icon; the .ico's 16, 24 and 32 px pictures come from the small one. `launcher/ui/img/logo.bmp` (1058 x 154 px) is `hotel-luigi-lockup.svg` as the launcher reads pictures (8 bit, alpha in the palette, premultiplied): the name on the title screen.

The letters are drawn as shapes, so no font is needed.
