---
name: etikett
description: Design and print small sticky labels on the user's Fichero 5836 (AiYin D11s) Bluetooth label printer with the etikett command. Use when asked to print, make or design a label or sticker, or to label a batch of things.
---

# Printing labels with Etikett

The printer is a thermal one: black on 14 mm wide labels, usually 30 mm long, 8 dots to the millimeter.

Printing uses up real labels. Render first, look at the picture, and print only when the user asked for a print.

```bash
etikett render --text "Winter clothes" -o /tmp/label.png     # look at it
etikett print --text "Winter clothes" --copies 2             # print it
etikett print --qr "https://example.com" --text "Scan me"
etikett print "Guest Wi-Fi"                                  # a label from the user's library, by name
etikett print label.etikett --set Name=Bob --set Desk=12     # fill in {Name} and {Desk}
etikett print label.etikett --table people.csv               # one label for each row, the first row has the names
etikett print --list spices.txt                              # one label for each line, no row of names
etikett print label.etikett --list spices.txt                # the same, on a label with {1} where the line goes
etikett check label.etikett --json                           # what is wrong with it, before printing
etikett list --json                                          # the user's library
etikett templates                                            # more than 100 designs to start from
etikett sets                                                 # sets of labels others made; `templates` has theirs too
etikett sets add spices.etikett                              # add a set to the library
etikett sets make a.etikett b.etikett --name "Spices" -o spices.etikett   # many labels in one file, to share
etikett symbols plug                                         # names of symbols, in English or the desktop's language
etikett status --json                                        # battery, and what keeps it from printing
```

For anything more than a line of text, start from a template and change its texts. `-` reads a label from standard input, so no file is needed:

```bash
etikett templates "USB-C cable" > /tmp/cable.etikett         # then edit the texts
etikett templates "Hard drive" | sed 's/4 TB/8 TB/' | etikett render - -o /tmp/label.png
```

Every command takes `--json`, and exits with 1 and a message on stderr when it fails. `--simulate` prints to a pretend printer.

## The .etikett file

JSON. Positions are in dots from the paper's top left corner: 240 by 112 for 30 by 14 mm. Keep everything inside x 16 to 224 and y 12 to 100, the rest is out of the head's reach. For other lengths the right limit is length in mm times 8, less 16.

```json
{
  "etikett": 1, "length": 30, "width": 14, "paper": 0,
  "elements": [
    {"type": "symbol", "x": 16, "y": 20, "w": 72, "h": 72, "symbol": "package"},
    {"type": "text", "x": 100, "y": 12, "w": 124, "h": 88, "text": "Winter\nclothes", "align": 0}
  ]
}
```

- Every element: `x`, `y`, `w`, `h`, `turns` (quarter turns clockwise), `invert` (white on black).
- `text`: `text`, `font`, `bold`, `italic`, `align` and `valign` (0, 1, 2), `fit` (as large as the box allows, the default) or `size` in dots.
- `code`: `text`, `format` (QRCode, DataMatrix, Aztec, PDF417, Code128, Code39, EAN13, EAN8, UPCA, ITF), `caption`, `level` (L, M, Q, H). Give a QR code the full 88 dots.
- `symbol`: `symbol`, a Lucide icon name, see `etikett symbols`; `stroke` in tenths, 20 is normal.
- `shape`: `form` (rounded, rectangle, ellipse, line), `thickness`, `filled`, `corner`.
- `image`: `data`, a base64 PNG; `mode` (auto, drawing, photo, atkinson, pattern).
- `paper`: 0 for labels with gaps, 1 for black marks, 2 for endless tape, which can't be printed yet.
- In texts: `{date}`, `{date+7d:d MMM}`, `{time}`, `{n:000}` to count up, `{Column}` from a table, and `{1}` for the line of a list.

A set to share is one file with whole labels in it, without an `id` and each with a `name`: `{"etikett": 1, "name": "Spices", "labels": [{…}, {…}]}`. `etikett check` takes a set too.
