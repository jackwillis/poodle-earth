# Systemless screenshots of Poodle Earth 0.1.6

These images were captured on 2026-12-30 from the published Classic PowerPC
application, commit `fa5821a8ab7cb9a888b1703ed9e13780022a2084`, using
Systemless 0.146.0 on Linux x86-64. They are original screenshot outputs, without
cropping, rescaling or retouching. They are not native Mac OS screenshots.

- Poodle Earth archive: `PoodleEarth-0.1.6-fa5821a.sit`.
- Archive SHA-256: `01be0a6a602556c56cc99078314893363b92cec09813f431d06288ec1550112b`.
- Systemless Linux archive SHA-256: `05d9ccbee425de8d59d37728e33ffcfc83f5b060ad1665d5042455c82e08a508`.
- Both archives matched their published checksums.
- Screen: 1280×960; default PowerPC depth; `classic-system7` runtime theme.
- Mode: headless structured play, native integrations disabled, no Apple system media.

Systemless substitutes its own Toolbox implementation, fonts and window chrome.
The captures demonstrate the released application's views, not actual Mac OS
appearance, compatibility, memory behaviour or G4 performance.

| Website image | Subject | PNG SHA-256 |
| --- | --- | --- |
| [systemless-v016-tokyo.png](../../../site/images/systemless-v016-tokyo.png) | Tokyo selected; marker and city card | `bfa3db953072498afabd8b1178a6b85b787c32ae6bb87f93776956eaa87c9b8a` |
| [systemless-v016-find.png](../../../site/images/systemless-v016-find.png) | Find query `tokyo`, with matching city result | `4580783a64dd1ba3b97861a12c049263294899ff7b00348de35533c50a254041` |
| [systemless-v016-relief.png](../../../site/images/systemless-v016-relief.png) | Relief at the default camera | `aa7fd75fcb6c33cc613330d744aeca299a9d57a02b525e2977a72586a291c341` |

The Find capture followed Command-F and the typed query `tokyo`; Return selected
the result, hid Find and turned the globe. Relief was chosen in the application's
look controls. Each selected or changed globe was given 900 simulated frontend
ticks before capture. The two play runs completed without instruction-budget
exhaustion; they contained no pixel assertions. The PNGs were visually inspected.
See [the capture evidence](https://github.com/jackwillis/poodle-earth/issues/157#issuecomment-8214010996).

Use short visible captions naming Systemless. Future captures from the released
application on native Mac OS or Linux/X11 may replace these files and captions;
record their exact build, capture environment, dimensions and transformations.
Retain the older authentic G4 image as historical evidence while it is used.
