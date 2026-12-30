# Contributing

Bug reports, label sets, translations and fixes are all welcome. For something big, open an issue first, so we can talk about it before you build it.

## Build and test

C++20 and Qt Quick.

```bash
sudo pacman -S --needed git base-devel cmake qt6-base qt6-declarative qt6-svg zxing-cpp bluez
bin/test                              # builds, and tests everything without a printer
build/etikett open --simulate         # the app with a pretend printer
cmake --install build --prefix ~/.local   # puts your build in the launcher
```

The same tests run on every pull request.

## Where things are

| | |
| --- | --- |
| `src/starters.cpp` | The templates. The tests check that each fits and that its codes scan |
| `sets/` | Sets of labels to share. [How to add yours](sets/README.md), no code needed |
| `src/i18n/` | Translations. `en.json` lists every text. For a new language, copy it, translate the right side, and add the file to `src/resources.qrc`. `symbols/` has the words that find the symbols, one file per language, with the usual word first |
| `src/render.cpp` | From a label to the printer's dots |
| `src/protocol.h`, `src/bluezlink.cpp` | What the printer understands, and Bluetooth |
| `src/*.qml` | The window |

## Good to know

- A fix comes with a test that fails without it.
- A new text goes into `en.json` too, or the tests fail.
- If it changes what comes out of the printer, say whether you tried it on paper.
- What you contribute falls under the [MIT license](LICENSE).
