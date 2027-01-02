# Changelog

## Unreleased

- Lines you typed with Enter stay whole when the text grows to fit its box, as long as it stays readable.
- The library shows the labels you deleted, and puts them back, until you empty the trash.
- Paste a list and get a label for each line, without a row of names above it. In the terminal: `etikett print --list spices.txt`.
- Find symbols in Dutch too: "koffie", "kabel" and "kerstmis" show what you mean, in the window and with `etikett symbols`. English words keep working.
- Print from the library without opening a label: one, the ones you select, or a whole set. When they need different paper, it says so first and prints them one roll at a time.
- Keep order in the library: favorite labels and templates come first, sort by date or by name, and rename a label without opening it.
- Endless paper is no longer offered, until it is tried on the printer. After a print the printer looks for a gap, and would feed about 30 cm. A label that already has it still opens, and says why it can't be printed.
- The labels for spice jars fit with a wide font too, such as DejaVu Sans. Their letters are a little smaller.
- Pick a template and fill it in right away: all its texts and codes are below each other, `Enter` or `Tab` goes to the next one, and `Enter` in the last one goes to Print. Any label shows them when nothing is selected.
- The symbol group Tools no longer shows a hazelnut between the bolts.

## 0.1.0

The first release.

- Design labels with text, QR codes and barcodes, pictures, 2,200 symbols and shapes, and see every dot as it will print.
- Print over Bluetooth on a Fichero 5836, without pairing.
- More than 100 templates, and six sets of ready labels to add: TV and consoles, home network, chargers, spice jars, moving boxes, and screws and bolts.
- Share your own labels as a set, in one file.
- Batches from a table, with counters and dates.
- A quick label window, and commands for the terminal and for coding agents.
- Follows the Omarchy theme, in English and Dutch.
