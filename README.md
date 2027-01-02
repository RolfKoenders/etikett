<div align="center">

<img src="share/etikett.svg" width="96" alt="">

# Etikett

Design small labels and print them over Bluetooth on a **Fichero 5836**.<br>
A native [Omarchy](https://omarchy.org) app that follows your theme and works from the keyboard.

<img src="docs/etikett.png" alt="A label with a QR code and the text Router, Hallway">

</div>

## What it does

- **What you see is what prints.** The screen shows the printer's own dots.
- **Text, codes, pictures, 2,200 symbols and shapes,** in any font you have installed.
- **Codes that scan.** Etikett reads its own QR and barcodes back, and warns you when a phone couldn't.
- **Things make room.** Add a code to a label, and the text moves aside.
- **Batches.** Paste a list for a label per line, or a table and `{Name}` differs on every label. `{n:00}` counts, `{date+5d}` is five days from now.
- **Sets to share.** Put your labels in one file for someone else, or add theirs.
- **No pairing, no save button.** Turn the printer on and print. Every label is kept in the library.

## More than 100 templates

For cables, consoles, computers, the kitchen, storage, the workshop, plants and more. Pick one, change the words, print.

<img src="docs/templates.png" alt="Sixteen of the templates">

<img src="docs/library.png" alt="The library">

## Share your labels

<img src="docs/sets.png" alt="Labels for TVs and consoles, a home network, chargers, spice jars, moving boxes, and screws and bolts">

Made a good set of labels? Press **Share** in the library, and they go into one file. Whoever opens it gets them as a group in their own library. Etikett warns you when there is a Wi-Fi password among them.

[Get a set](sets), or add yours with a pull request.

## Install

On Omarchy, or any Arch Linux with Hyprland, this builds the package and installs it:

```bash
mkdir -p ~/.cache/etikett && cd ~/.cache/etikett
curl -fLO https://raw.githubusercontent.com/RolfKoenders/etikett/master/packaging/arch/PKGBUILD
makepkg -si --nocheck
```

Etikett is now in your launcher. Run the same lines for a newer version, and `sudo pacman -Rns etikett` to remove it.

It is also in [OmaStore](https://github.com/KitsuneForgering/OmaStore), as `RolfKoenders/etikett`. To build from a checkout, see [CONTRIBUTING.md](CONTRIBUTING.md).

## Keys

| | |
| --- | --- |
| `T` `C` `Y` `I` | Text, QR code, symbol, picture |
| `O` | Library and templates |
| `Ctrl+Space` `Ctrl+P` | In the library: select a label, and print what is selected |
| `Ctrl+B` `F2` | In the library: make a label or template a favorite, and rename a label |
| `Space` `Enter` | Print |
| `P` | Printer, and a test label to line up the print |
| `?` | All the others |

## One quick label

<img src="docs/quick.png" width="420" align="right" alt="The quick label window">

`etikett quick` opens a small window: type, `Enter`, printed.

Give it a key of its own in Hyprland.

<br clear="right">

## From the terminal

```bash
etikett print --text "Winter clothes" --copies 2
etikett print --qr "https://omarchy.org" --text "Scan me"
etikett print label.etikett --table people.csv
etikett print --list spices.txt
etikett templates "USB-C cable" | sed 's/100 W/60 W/' | etikett print -
etikett render --text "Look first" -o label.png
etikett sets add spice-jars.etikett
```

`etikett help` lists the rest. Every command takes `--json`, and `--simulate` prints to a pretend printer.

## With an agent

```bash
etikett skill install
```

This teaches Claude Code and other coding agents to design, check and print labels. Then ask for "a label for each of my HDMI cables". They look at a picture of the label first, and only print when you ask.

## The printer

The Fichero 5836, sold by Action, is an AiYin D11s: 203 dpi, made for labels of 14 mm wide. Print off center? Press `P`, print the test label, and move the print until the cross is in the middle.

## Thanks

- [fichero-printer](https://github.com/0xMH/fichero-printer) worked out the printer's language, and [LTF Fichero Printer](https://github.com/LatinoF/LTF-Fichero-Printer) measured where the print lands.
- [Stickler](https://github.com/JulianLorenzon/stickler), [fich-print](https://github.com/gerard5/fich-print) and [label-studio](https://github.com/remb0/label-studio) wrote down how these printers behave.
- [Lucide](https://lucide.dev) drew the symbols, and [ZXing-C++](https://github.com/zxing-cpp/zxing-cpp) makes and reads the codes.
- [Omarchy](https://omarchy.org) gave the app its starting point, and [Omacut](https://github.com/omacom/omacut) its file picker. It is all built with [Qt](https://www.qt.io).

Etikett isn't made by or connected to Fichero, Action or Omarchy.

## License

[MIT](LICENSE). The symbols and the parts from Omarchy keep [their own licenses](licenses). Want to help? See [CONTRIBUTING](CONTRIBUTING.md).
