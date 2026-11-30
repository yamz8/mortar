# Mortar

Construction estimating for [Omarchy](https://omarchy.org). Keep a price book
of items and assemblies, import the quantities from a
[Plumb](https://github.com/yamz8/plumb) takeoff, add waste, overhead, and profit, see the cost by
CSI division, and export the bid as a PDF and the schedule of values as a CSV
that Spire imports.

![Mortar pricing an estimate, with the cost by division beside it](docs/screenshot.png)

## What it does

- **One price book for every estimate.** Items are priced per unit with
  material, labor, and equipment costs and a waste percent. An item's code is
  its MasterFormat number (`09 21 16`), and its first two digits put its cost
  in a CSI division. Import a price list from any spreadsheet with Code,
  Description, Unit, Material, Labor, Equipment, and Waste columns.
- **Assemblies.** Build a wall type, footing, or door opening once from
  items, so much of each per unit of the assembly (18 SF of board and 3 LF of
  stud per LF of partition), and price a whole takeoff line with it.
- **Imports Plumb takeoffs.** Each item's total across the sheets becomes a
  line. Import the takeoff again after the drawings change and the
  quantities update while the pricing stays. A takeoff item priced once is
  remembered by name, so the next job's "Interior partition" prices itself.
  Mortar shows what an import would do before anything changes.
- **Waste, overhead, and profit.** Waste is added to the material quantity
  only (offcuts cost material, not labor), by each item's own percent or one
  set for the line. Overhead is a percent of direct cost; profit a percent of
  direct cost and overhead.
- **Allowances and alternates.** Carry a sum for work not yet chosen, like
  a door hardware allowance; it is added to the bid with no overhead or
  profit, as AIA A201 has it. Price alternates for the owner to take, adds
  or deducts; the bid lists them under the total with boxes to tick, and the
  ones accepted join the contract.
- **Cost by CSI division**, with material, labor, equipment, and the waste
  included, as you price.
- **Exports the bid** as a PDF: the total, the work by division (marked up,
  or with overhead and profit shown), the allowances, the alternates, your
  inclusions, exclusions, and terms, and lines to accept it. Letter or A4 paper, depending on the language.
- **Exports the schedule of values** for Spire: one lump-sum line per
  division with the markups spread over them, then one per allowance and
  accepted alternate, adding up to the contract to the cent. In Spire, press I (or run `spire import`) and pick the file.
- **Estimates keep their prices.** Each `.mortar` file holds a copy of the
  prices it was priced with, so changing the price book never changes a bid
  you've sent. Opening an older estimate says what changed, and U takes the
  new prices. Price book edits made while an estimate is open apply to it.
- **Saves as you go**, with undo. The price book lives in
  `~/.local/share/mortar/pricebook.json`.
- Follows the Omarchy theme, light or dark, window rounding, and language live.

## Keyboard

| Key | Action |
| --- | --- |
| 1 2 3 4 | Estimate, price items, assemblies, allowances and alternates |
| Space | Edit the selected row (price an unpriced line) |
| Enter | Save and move down |
| Tab / Shift + Tab | Save and move across |
| Esc | Put the value back, then deselect |
| ↑ ↓ or J K | Previous or next row |
| A | Add a line, item, assembly, or allowance |
| Shift + A | Add an alternate |
| X | Mark the selected alternate accepted or not |
| P | Price the selected line |
| C | Add an item to the selected assembly |
| → | Edit the selected assembly's items |
| ← | Back to the assemblies |
| Alt + ↑ ↓ | Move the line up or down |
| Delete | Delete the selected row |
| I | Import a Plumb takeoff |
| U | Update prices from the price book |
| Ctrl + E | Export the bid |
| Ctrl + Shift + E | Export the schedule of values |
| Ctrl + , | Estimate details and notes |
| Ctrl + N / Ctrl + O | New or open estimate |
| Ctrl + Z / Ctrl + Shift + Z | Undo, redo |
| ? | Show every shortcut |
| Q | Quit |

## Command line

Every command works without a window, takes `--json`, and exits 0 or 1 with
errors on stderr. `--pricebook <file>` uses another price book.

```sh
mortar add-item --code "09 21 16" --description "Gypsum board 5/8" --unit SF --material 0.62 --labor 0.95 --waste 10
mortar add-assembly --name "Interior partition" --unit LF
mortar add-component "Interior partition" "Gypsum board 5/8" --factor 18
mortar import-prices prices.csv

mortar new job.mortar --name "Harbor Street" --client "Harbor Holdings" --overhead 10 --profit 8
mortar import job.mortar takeoff.csv --dry-run
mortar import job.mortar takeoff.csv
mortar lines job.mortar
mortar price job.mortar Doors "Flush wood door"
mortar add-allowance job.mortar --description "Door hardware" --amount 5000 --division 08
mortar add-alternate job.mortar --description "Solid-core doors" --amount 2400
mortar set-alternate job.mortar ALT1 --accepted yes
mortar summary job.mortar
mortar export job.mortar bid.pdf
mortar sov job.mortar sov.csv && spire import job.spire sov.csv
mortar open job.mortar
```

`mortar help` lists every command. `mortar skill install` installs a short
skill so coding agents know how to use them.

## Build

Needs `cmake`, `make`, a C++ compiler, and Qt 6 (base, declarative,
wayland), all of which come with Omarchy.

```sh
bin/build      # build/mortar
bin/test       # tests, including the real window driven offscreen
bin/install    # builds and installs the package, so Mortar is in the launcher
```

## License

MIT
