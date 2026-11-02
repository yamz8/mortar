---
name: mortar
description: Construction estimating with the mortar command. Use when asked to price a takeoff, build or change a construction estimate or bid, manage a price book of items and assemblies, apply waste, overhead, or profit, break costs down by CSI division, carry allowances or price alternates, or produce a bid PDF or a schedule of values for Spire.
---

# Mortar

Mortar keeps one price book (items and assemblies) for every estimate, and
one `.mortar` file per estimate. Every command works without a window,
takes `--json`, exits 0 or 1, and prints errors on stderr. Changes are saved
as they are made.

## Price book

- Items are priced per unit: `--material`, `--labor`, `--equipment`, and a
  `--waste` percent that is added to the material quantity only.
- An item's `--code` is its MasterFormat number (`09 21 16`); its first two
  digits are the CSI division the cost is reported under.
- An assembly is priced per one of its own unit from items, so much of each
  per unit (`--factor`): 2 SF of drywall per LF of partition, say.

```sh
mortar items                                    # list, --json for numbers
mortar add-item --code "09 21 16" --description "Gypsum board 5/8" --unit SF --material 0.62 --labor 0.95 --waste 10
mortar set-item "09 21 16" --labor 1.05
mortar import-prices prices.csv                 # Code, Description, Unit, Material, Labor, Equipment, Waste
mortar assemblies
mortar add-assembly --name "Interior partition" --unit LF --code "09 21 16"
mortar add-component "Interior partition" "Gypsum board 5/8" --factor 18
```

## Estimates

```sh
mortar new job.mortar --name "Harbor Street" --client "Harbor Holdings" --overhead 10 --profit 8
mortar import job.mortar takeoff.csv --dry-run  # Plumb CSV export; look first
mortar import job.mortar takeoff.csv
mortar lines job.mortar                         # numbered lines; unpriced ones say so
mortar price job.mortar 3 "Interior partition"  # by line number or description
mortar add-line job.mortar --description "Dumpster" --quantity 4 --unit EA --price "Dumpster haul"
mortar set-line job.mortar 3 --waste 12         # empty --waste goes back to each item's own
mortar add-allowance job.mortar --description "Door hardware" --amount 5000 --division 08
mortar add-alternate job.mortar --description "Solid-core doors" --amount 2400
mortar add-alternate job.mortar --description "Omit storage ceilings" --amount -1850   # a deduct
mortar set-alternate job.mortar ALT1 --accepted yes  # when the owner takes it
mortar allowances job.mortar; mortar alternates job.mortar
mortar summary job.mortar                       # cost by division, markups, bid total
mortar export job.mortar bid.pdf
mortar sov job.mortar sov.csv                   # then: spire import project.spire sov.csv
```

- Importing a takeoff again updates quantities of lines from the takeoff
  (matched by item name and unit) and keeps their pricing; lines it no
  longer has are kept and reported.
- A takeoff item priced once is remembered by name, so the next takeoff
  with the same item name is priced on import.
- An estimate keeps the prices it was priced with. `mortar update-prices`
  takes the price book's current prices.
- Overhead is a percent of direct cost; profit a percent of direct cost
  plus overhead. The schedule of values has one lump-sum line per CSI
  division with the markups spread over them, adding up to the bid exactly.
- Allowances are fixed sums added to the bid after overhead and profit,
  with no markup. Alternates are prices to the owner (markups included),
  listed under the base bid and not in it; accepted ones are added to the
  contract. The schedule of values gets a line per allowance (AL1, AL2, ...)
  and per accepted alternate (ALT1, ...), adding up to the contract.
- Allowances and alternates are named by number, code (AL2, ALT1), or
  description.
- Lines that are not priced are left out of the totals; `summary` says how
  many. Check that before exporting.
- `--pricebook <file>` uses another price book, for trying things out.
