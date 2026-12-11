# MusicBrew icon and logo

A cup of coffee seen from above that is also a knob: the handle is the pointer and the arc is the level, turned up
past halfway. It borrows the brass knobs and amber rings from the app itself. All of it is drawn by
`tools/packaging/make_icon.py`, so change the script and run it again rather than editing these files.

| File | Use |
|---|---|
| `packaging/icons/musicbrew.svg` and `musicbrew-16.png` to `-512.png` | The app icon: brass cup knob with an amber level on the Copper Kettle green tile. 32 px and below use a thicker arc and less detail. |
| `musicbrew-mark.svg` (`-small.svg` for 32 px and below) | The cup knob on its own with an orange level, for light backgrounds and the web. |
| `musicbrew-logo-on-dark.svg` / `.png` | App icon with the lowercase name, for dark backgrounds. |
| `musicbrew-logo-on-light.svg` / `.png` | The mark with the lowercase name, for light backgrounds. |

The name is always lowercase in the logo: **music** plus **brew**, in Red Hat Display Bold, turned into outlines.

Colours: brass `#F6D58E` to `#B8862E`, coffee `#6B3517` to `#2E1408`, amber `#FFB22E`, tile `#1E352D` to `#0C1512`,
cream `#F3E6C8`; orange `#FF6A2B`, ink `#1E1A16`, brew orange `#E2481A`.
