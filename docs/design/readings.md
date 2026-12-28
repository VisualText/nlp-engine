# Readings on nodes: design

**Status:** built, for engine 4.3.0. The code is in `lite/readings.cpp`.

A *reading* is one complete analysis of a word: its part of speech, root and
features together. This design lets a rule match one reading of an ambiguous
word, and lets a pass rule readings out.

## The problem

*leaves* is two words: the plural of *leaf*, or a form of the verb *leave*.
Loaded from `en-full-feat.dict`, its node carries:

    noun=1 verb=1 root=leaf number=plural vform=pres3sg tense=present person=3

The tokenizer keeps the first value of each attribute, so the noun's root sits
beside the verb's form. A rule that finds the verb gets the root *leaf*.

In `en-full-feat.dict`:

| | Words |
|---|---|
| All words | 173,709 |
| More than one reading | 24,214 |
| Lose a root, number, tense or verb form | 13,918 |
| End up with features that fit none of their readings | 9,887 |

## What exists already

When a `.dict` has a `.kbb` of the same name, the tokenizer sets `meaning` on
the node, pointing at the word's entry in the `.kbb`. That entry keeps the
readings apart:

    leaves:
      m01: pos=noun root=leaf number=plural
      m02: pos=verb root=leave vform=pres3sg tense=present person=3 number=singular

`en-full.dict` and `en-full.kbb` are such a pair. An analyzer can walk these
entries today, but only with a loop in `@POST` or `@CHECK`. Before
4.3.0 two things were missing: a rule element couldn't test a reading, and a
node couldn't record that a reading had been ruled out.

## Design

### Where a node's readings come from

1. The node's `readings` attribute, if it has one: a list of KB concepts.
2. Otherwise the `m01`, `m02`, ... children of its `meaning`.
3. Otherwise `meaning` itself, for an entry with its attributes on one line
   (`bears: root=bear`).
4. Otherwise it has none.

`readings` is written only when a pass narrows the list. Until then nothing is
added to the node, so an analyzer that doesn't use readings gets the same tree
as today, at no cost in memory.

Readings are shared KB concepts and are never changed. Only a node's list of
them changes, so ruling out a reading of one *leaves* doesn't affect the next.

### Matching in a rule

    _xNIL <-
        _pro
        _xALPHA [reading="pos=verb vform=past"]
        @@

The element matches if **one single reading** has every listed value. The
string is written like a `.dict` line, without the word; a value with blanks
goes in double quotes. The same tests work in a `@PRE` region:
`<1,1> reading("pos=verb");`. A malformed condition is reported when the rule
loads.

    _xALPHA [allreadings="pos=noun"]

`allreadings` matches if every remaining reading fits, that is, if the word is
certainly a noun. A node with no readings matches neither.

Both combine with the existing element keys. The grammar needs no change:
`reading="pos=verb vform=past"` already parsed, as a test of an attribute
called `reading`. That meaning is gone; use `vareq` for such an attribute. No
analyzer in visualtext-files, parse-en-us or the engine's `analyzers` folder
uses the name.

### Functions

| Function | Result |
|---|---|
| `readings(N(1))` | Array of the node's readings |
| `findreading(N(1), "pos=verb")` | The first reading that fits, or 0 |
| `keepreadings(N(1), "pos=verb")` | Drops the readings that don't fit; returns how many are left |
| `dropreadings(N(1), "pos=verb")` | Drops the readings that do fit; returns how many are left |

A reading is an ordinary KB concept, so `strval` reads its attributes.

`keepreadings` and `dropreadings` never remove the last reading. If nothing
would be left they change nothing and return 0, so one wrong rule can't leave a
word with no analysis.

### Example

    @NODES _ROOT
    @POST
        keepreadings(N(2), "pos=verb");
        L("r") = findreading(N(2), "pos=verb");
        N("stem",2) = strval(L("r"),"root");
    @RULES
    _xNIL <- _pro _xALPHA [reading="pos=verb"] @@

For *He leaves*, the stem is *leave*.

### Keeping the old attributes in step

After `keepreadings(..., "pos=verb")`, the node would still say `noun=1`, and
older rules would still see a noun. So narrowing also updates the
part-of-speech flags (`noun`, `verb`, ...) and `pos num`. No other attribute is
touched.

### New nodes

A node built by a rule doesn't inherit readings, just as it doesn't inherit
other attributes. A rule passes them up explicitly:

    S("readings") = readings(N(1));

## What this leaves out

- **Readings from a `.dict` alone.** They need a matching `.kbb`. A `.dict`
  merges its lines when it loads, and changing that affects every analyzer.
- **Adding a reading.** This comes with the FST step, which will create
  readings for unknown words as KB concepts. The rules and functions above then
  work on them unchanged.
- **Agreement** between two elements, and "or" inside a condition
  (`pos=noun|adj`).

## Tests

`.github/workflows/tests/readings` runs interpreted and compiled on Linux,
macOS and Windows. It covers:

- *saw*, *leaves*, *left* and *walked*, each matched by the right reading.
- A condition that mixes two readings (`root=leaf vform=pres3sg`) never matches.
- Two *leaves* in one text, narrowed differently.
- Narrowing never removes the last reading.
- The part-of-speech flags follow the narrowing.
- A new node has no readings until a rule passes them up.

Before release, the analyzers in the `analyzers` folder, parse-en-us among them,
were compared with the previous engine: same trees and output.

## Decisions

Settled 2026-12-28:

1. Readings need a `.kbb` in 4.3.0. `.dict` loading stays as it is.
2. Narrowing updates the part-of-speech flags.
3. The names are `reading=`, `allreadings=`, `readings()`, `findreading()`,
   `keepreadings()` and `dropreadings()`.
