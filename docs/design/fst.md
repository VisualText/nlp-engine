# Finite-state morphology: design

**Status:** built, for engine 5.0.0. It builds on [readings](readings.md). The
transducer code is in `cs/libconsh/fst.cpp`.

A finite-state transducer (FST) is a compact machine that turns a word into its
analyses: *abalamos* into `abalar` + verb + first person plural. This design
lets an analyzer use one for words its dictionary doesn't have.

## The problem

A dictionary lists every form of every word. That works for English. A verb in
Portuguese has about 47 forms, and a word that isn't listed gets no analysis at
all.

An FST handles both parts of this:

- **Size.** It stores shared beginnings and endings once.
- **Unknown words.** Its rules can also cover words that nobody listed.

## What I measured

The test data was `pt-verbs1200-full.kbb` from visualtext-files, compiled with
foma, a free FST compiler.

| | |
|---|---|
| Verbs | 1,211 |
| Distinct forms | 57,865 |
| Readings | 86,303 |
| Size as a `.kbb` | 4.3 MB |
| Size as an FST in text form | 80 KB |
| Forms whose readings came back wrong | 0 |

29 of the forms are faulty in the `.kbb` itself, such as `abra�ar` for
*abraçar* and `prouve/prazeu`, two forms in one entry.

The engine analyzes a word it hasn't seen in about 22 microseconds, most of it
spent making KB concepts. Much larger transducers haven't been measured.

For unknown words, I took the regular endings from half of the verbs and tried
them on the 606 others:

| Verbs in | Forms with every right reading offered |
|---|---|
| -ar | 94% |
| -ir | 76% |
| -er | 67% |
| All | 80% |

The catch is what else is offered: on average 4.2 readings and 2.8 possible
roots per form. The noun *mesa* also comes out as a form of a verb *mesar*,
which doesn't exist. **A listed word can be trusted; a guess can't**, and the
design keeps the two apart.

## Design

### The file

An FST is a file ending in `.att`, in `kb/user` beside the `.dict` and `.kbb`
files. It is loaded when the analyzer starts.

`.att` is the AT&T text format, one arc per line. foma and HFST, the two common
free FST compilers, both read and write it. The engine gets its own small
reader and no new library to link.

The analysis is on the upper side and the word on the lower side, which is the
usual convention for both tools.

### What the analysis looks like

Single letters make up the root. Everything else is a tag, written like an
attribute in a `.dict` file with a `+` in front:

    abalamos   ->   abalar+pos=verb+tense=present+person=1+number=plural

That becomes the reading
`pos=verb root=abalar tense=present person=1 number=plural`.

Transducers made by others use their own tags, such as `+V` or `<vblex>`. A
file of the same name ending in `.tags` translates them:

    +V      pos=verb
    +Pres   tense=present
    +1P     person=1 number=plural

A tag with no attributes after it is ignored in analyses. A tag that isn't
listed is reported when the file loads. A symbol of several letters that also
occurs in words, such as the digraph `lh`, is part of the root, not a tag.

### In the tokenizer

After the dictionary lookups fail (as written, lowercase, capitalized), the
`dicttok` and `dicttokz` tokenizers try the transducers on an alphabetic token.
**A word whose dictionary entry gives a part of speech never reaches them**, in
the `.dict` or in a reading of its `.kbb`. An analyzer without a `.att` file
runs exactly as before.

An entry with no part of speech says something else about the word: that *acre*
is a state, or *casa* part of an address. Such a word gets readings too. Its
node keeps everything the dictionary gave it, including a `meaning`, in which
case the readings go in the node's `readings` attribute. Guessers are not tried
on it, as the word is known.

If the word is found, its node gets:

- `meaning`, a KB concept whose children `m01`, `m02`, ... are the readings, as
  for a `.kbb` word. `reading=`, `keepreadings()` and the rest then work.
- The part-of-speech flags (`verb=1`) and `pos num`, the number of different
  parts of speech, as for a `.dict` word.
- Any other attribute that is the same in every reading. *abalamos* gets
  `root=abalar`; its tense is left to the readings, because they differ.

A word is tried as written, then in lowercase. If several transducers know it,
their readings are put together.

Each distinct word is analyzed once and its concept kept, as for the lazy
`*full` files. The concepts go under a top concept `morph`, not in the
dictionary, so a function that asks whether a word is in the dictionary gives
the same answer as before.

### Guessing

A transducer whose name ends in `-guess`, such as `pt-verbs-guess.att`, is
tried only if no other transducer knows the word. It gets the lowercase form
first, since any letters will do for it and *Blogamos* would give the root
*Blogar*. Its readings carry `guess=1`,
so a rule can choose:

    _xALPHA [reading="pos=verb guess=1"]

To turn guessing off, leave the file out.

### In code

| Function | Result |
|---|---|
| `morph("abalamos")` | Array of readings from the transducers, guesses included if nothing else is found |
| `morph("abalamos", "pt-verbs")` | The same, from one transducer |

`morph()` doesn't look in the dictionary first. It is the way to get readings
the dictionary lacks, for example the verb reading of a word listed only as a
noun:

    S("readings") = morph(N("$text",1));

### Errors and limits

- A malformed `.att` or `.tags` line is reported with its line number, and that
  transducer isn't used.
- A transducer can contain a loop that produces output without reading a
  letter. Lookup doesn't go around it again.
- Lookup stops at 100 readings or 100,000 steps for a word, and reports it once
  for each transducer.
- Flag diacritics, a device some large grammars use, are not supported at
  first. Such a file is refused, with advice to remove them in foma or HFST.
- Weights are used only to order the readings, lowest first.
- foma writes a blank as itself and HFST as `@_SPACE_@`. Both are accepted.

### Compiled analyzers

`morph()` and the tokenizer step run the same code compiled. The `.att` and
`.tags` files stay on disk, like the `*full` files, so they must be deployed
with the analyzer.

An analyzer run by `callanalyzer()` brings its own transducers. If it is
compiled and one is missing from its `kb/user` folder, that is reported.

## Writing a transducer

The engine only reads transducers. Someone who writes one uses foma or HFST,
separate programs, and exports with `write att`. Still to do: the Portuguese
lexicon in visualtext-files as a first example, with the script that makes it.

A way to write such rules in NLP++ itself could come later. It would produce
the same machine, so nothing here would change.

## What this leaves out

- **Producing forms** (`abalar` to `abalamos`). It is the same machine run the
  other way, and comes with `inflect()` in the next step.
- **Splitting a word into parts**, as German compounds or Turkish suffixes
  need. One token stays one token.
- **Verbs with attached pronouns** (*dar-lhe*). The hyphen already splits them
  into tokens, and rules can join them.
- **Spelling correction** through a transducer.

## Tests

`.github/workflows/tests/morph` runs interpreted and compiled on Linux, macOS
and Windows. It covers dictionary words, listed words, guesses, files from foma
and from HFST, `.tags`, weights, `join=` and `split=`, and `morph()`.

`.github/workflows/tests/morph-bad` checks that malformed files, unknown tags,
flag diacritics, endless loops and words with too many analyses are reported.

Before release, all 57,865 Portuguese forms were run through the engine, and
the bundled analyzers were compared with the previous engine.

## Decisions

Settled 2026-12-28:

1. The tokenizer uses a transducer automatically when there is one.
2. A name ending in `-guess` marks a guesser.
3. The Portuguese transducer uses the attribute names of `en-full.kbb`. The
   existing Portuguese files stay as they are.
4. This is 5.0.0. It was going to be 4.4.0, until the whole Portuguese lexicon
   (905,570 words) worked as one 3 MB transducer.
5. A word whose dictionary entry has no part of speech is analyzed too. At first
   any entry with attributes kept the transducers away, so lists of names and
   places would have hidden thousands of ordinary words.
