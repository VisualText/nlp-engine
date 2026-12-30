# Showing a form's weight: design

**Status:** built, for engine 5.1.4. It builds on
[morphology files](morph-kbb.md) and [`inflect()`](inflect.md).

In a morphology file, `weight=1` puts a form after another one with the same
meaning: *childes* after *children*. The engine sorts by it, but NLP++ can't see
it. `inflections("child","number=plural")` gives both forms, and nothing says
which one is second choice.

With this design, a reading shows its weight, and a condition can ask for it:

    inflections("child", "number=plural")             children, childes
    inflections("child", "number=plural weight=0")    children

## What the weights mean today

I counted the published files. They use only 0 and 1.

| | Readings | With `weight=1` | What most of those are |
|---|---|---|---|
| English | 201,867 | 1,896 (0.9%) | plurals (980), past forms and participles |
| Portuguese | 1,262,904 | 6,889 (0.5%) | second diminutives: *casita* beside *casinha* |
| Spanish | 668,994 | 47,481 (7.1%) | *-se* subjunctives (97%): *cantase* beside *cantara* |

- **`weight=1` doesn't mean rare or wrong.** *Cantase* is ordinary Spanish, and
  *burnt* is ordinary British English. *Childes* is a mistake in the lexicon. All
  three have `weight=1`. It only says that another form with the same meaning is
  preferred.
- **`weight=0` never leaves a gap.** Every root and set of attributes has a form
  without a weight, in all three files.

So `weight=0` is right for choosing words to write. For searching a text it can
be wrong: in Spanish it would miss every *-se* form.

## Design

### 1. A reading has its weight

A reading from a transducer gets the attribute `weight` if its weight isn't 0:

    childes:  m01: pos=noun root=child number=plural weight=1

- **None is written for 0.** So 99% of the English and Portuguese readings stay
  as they are, and so does the output of analyzers that print them.
  `numval(reading,"weight")` gives 0 when it is missing.
- A whole number is a number, as with other attributes. An `.att` file from
  foma or HFST can have weights such as 2.35. Those are read with `fltval()`.
- If an `.att` file has a tag that is itself called `weight`, the tag stays and
  the engine adds nothing.
- Two transducers can give the same reading with different weights. As now, the
  first is kept. Within one transducer, it is the lowest weight.

### 2. A condition can ask for it

`weight=1` needs nothing new. `weight=0` also fits a reading without the
attribute. That holds wherever a condition is used:

    inflections("cantar", "weight=0")          49 of the 54 Spanish forms
    _xALPHA [reading="pos=verb weight=0"]      in a rule
    keepreadings(N(1), "weight=0")             in code
    findreading(N(1), "number=plural weight=1")

- In `inflect()` and `inflections()`, `weight` is compared with the form's
  weight. It isn't counted as an attribute that wasn't asked for, so the order of
  the forms doesn't change.
- It must be equal, as for every other attribute. For weights that are
  probabilities, compare them in code.
- For readings from a dictionary, `weight=0` fits those that don't have the
  attribute.

### 3. The word's node doesn't get it

When all readings of a word agree on an attribute, the tokenizer also puts it on
the node, so `N("number")` works. `weight` is left out. `weight` is a likely name
for an analyzer's own variable, such as a patient's weight, and it would suddenly
be 1 on some words. 31,543 Spanish words have a single reading, with `weight=1`.

A `weight` that you wrote in your own dictionary is still put on the node.

## What changes for existing analyzers

- Code that goes through all attributes of a reading sees one more on those
  words.
- `inflect()`, `inflections()` and `morph()` give the same forms and readings in
  the same order.
- The morphology files don't change.
- On engine 5.1.1 and earlier, `weight=0` fits nothing: `inflect()` gives 0 and
  `inflections()` an empty array. The help will say that it needs 5.1.4.

## What this leaves out

- **Marking mistakes and variants apart.** *Childes* should be removed from the
  English file, and *burnt* could be marked as British. That is work on the
  files. It needs no change to the engine.
- **A function that gives the weight of a form.** `morph()` and `numval()` do it:
  take the reading whose root and attributes you mean.
- **`weight<2` and the like** in a condition. The published files have no use for
  it.

## Tests

- `tests/morph-kbb`, interpreted and compiled on all platforms: the attribute in
  `morph()`, `weight=0` and `weight=1` in each kind of condition, a word whose
  only reading has a weight, and `N("weight")` staying empty on it.
- `tests/morph`: an `.att` file with a weight of 2.35, and one with a tag called
  `weight`.
- All three published files: the same forms in the same order as in 5.1.1.
- Startup time, and time to look up a word.

## Help

**Morphology Files** (*Weights*), **inflect**, **inflections**, **morph**,
**findreading** and **New in Current Version**. The *Weights* section says what
`weight=1` means, with *cantase* as the example of an ordinary form that has it.

## Decisions

1. The attribute is called `weight`, as in the file.
2. It is left out when it is 0, and `weight=0` fits such a reading.
3. It isn't put on the node.
4. It is released as 5.1.4.
