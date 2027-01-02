# Morphology in a `.kbb` file: design

**Status:** built, for engine 5.1.0. It builds on [transducers](fst.md) and
[`inflect()`](inflect.md).

Today a transducer comes from outside NLP++, as an `.att` file that nobody can
read or edit. This design lets you write the same thing as a `.kbb`, in VS Code,
and makes that the normal way. The engine keeps reading `.att` files.

## What I measured

Portuguese: 1,231,774 readings of 905,570 words.

| | Size | Lines |
|---|---|---|
| `.att` | 3.1 MB | 194,000 |
| `.kbb`, every form listed | 104 MB | 2,137,000 |
| `.kbb`, endings listed once | 3.3 MB | 101,556 |

The last one was expanded again and gives exactly the same readings.

It is small because words share endings: 103,431 roots need only 833 sets of
them, and 132 of those sets cover 102,107 of the roots. Most sets are a small
change to another one. Writing only the differences takes 6,102 lines instead
of 19,629.

**Speed**, with 60,000 different words of the file:

| | `.att` | `.kbb` |
|---|---|---|
| Load, once at startup | 0.17 s | 0.39 s |
| Look up a word | 4.3 µs | 11 µs |
| States | 59,057 | 65,166 |
| Peak memory of the engine | 41 MB | 86 MB |

The peak is while the `.kbb` is read. Two things keep the lookup fast: a word's
own forms share their first letters with other words, and once the file is read,
states that lead to the same endings become one.

A word with forms of its own still shares its class. If its forms replace some of
the class, it shares the endings before and after those. Copying the class for each
such word made a file of 62,106 of them slow to load, and lookups reached their
limit and lost readings (#926).

## The file

A file in `kb/user` whose name ends in `-morph.kbb`, such as `pt-morph.kbb`:

    morphology
      classes
        verb-ar: pos=verb root=-ar
          m01: end=-ar vform=inf
          m02: end=-o tense=present person=1 number=singular
          m03: end=-ei tense=past person=1 number=singular
          m04: end=-e mood=subjunctive tense=present person=1 number=singular
        verb-car: like=verb-ar root=-car
          m01: end=-quei tense=past person=1 number=singular
          m02: end=-que mood=subjunctive tense=present person=1 number=singular
      words
        cantar: class=verb-ar
        ficar: class=verb-car
        ir: pos=verb
          m01: form=vou tense=present person=1 number=singular
          m02: form=fui tense=past person=1 number=singular

It is ordinary `.kbb` syntax, so the editor, its colors and `#` comments work.

### Classes

- `root=-ar` is the part of the root that the endings replace. *cantar* without
  *-ar* is *cant*, and `end=-ei` makes *cantei*. `end=-` adds nothing.
- Attributes on the class line go into every reading. Those on an `m` line go
  into that one. The names `m01`, `m02` only have to differ within a class.
- **`like=` takes the endings of another class.** Extra letters in `root=` go
  before them, so *verb-car* gets `-co` from `-o`. A line replaces the
  inherited ones that have the same attributes. Two forms with the same
  attributes are two lines. `end=none` removes a form the word doesn't have.

### Words

- `class=` can be given more than once: *casa* is a noun and a form of *casar*.
- Other attributes on the line go into all the word's readings:
  `gato: class=noun-o animal=1`.
- An irregular word lists whole forms with `form=`. With a class as well, a
  `form=` line replaces the class's form with the same attributes. One odd form
  then takes one line.

### Guessing

`guess=1` on an ending lets it apply to unknown words:

    m03: end=-ei tense=past person=1 number=singular guess=1

*instagramei* is then guessed to be from *instagramar*. As now, there must be
two letters before the ending, guesses carry `guess=1`, and they are tried only
when nothing else knows the word. So the separate `-guess` file isn't needed.

`guess=lower` (engine 5.1.1) is the same, but not for a word with a capital
letter, which is probably a name: *Fernando* is not a form of *fernar*. It is set
per ending, because it depends on the language and the ending: German writes
every noun with a capital, and Portuguese *-mente* says enough even at the start
of a sentence. The readings carry `guess=1` either way. `inflect()` ignores the
difference. In an `.att` file it is the tag `+guess=lower`. Engine 5.1.0 reads it
as `guess=1`.
Only endings that say something should be marked: `-o` ends every kind of word.

## In the engine

The file becomes the same `Fst` object in memory that an `.att` does. The
tokenizer, `morph()`, `inflect()`, rules and compiled analyzers don't change.
Endings marked as guesses become a second one, a guesser.

- **It isn't loaded into the KB** as other `.kbb` files are. If the first line
  isn't `morphology`, it is, so an existing file that happens to have such a
  name keeps working.
- **Order.** Forms with the same attributes come in the order of the file. The
  first is the one `inflect()` gives.
- **Mistakes** are reported with the file and line: an unknown class, a root
  that doesn't end as its class says, `like=` in a circle. That line is left out
  and the rest is used. An `.att` with a mistake is refused whole, but a file
  edited by hand shouldn't stop working over one word.
- **Compiled analyzers** read it from `kb/user` when they run, like an `.att`.

## Converting

    nlp -MORPH pt-morph.att pt-morph.kbb
    nlp -MORPH pt-morph.kbb pt-morph.att

- **From `.att`:** lists every form, finds the classes and writes them, the most
  used first. Class names are made up from the part of speech and ending, such
  as `noun-o-2`, and can be changed by hand. Its `.tags` are applied. A
  transducer that accepts endless words, such as a guesser, is refused.
- **To `.att`:** for foma and HFST. Guessed endings go to a second file,
  `pt-morph-guess.att`.

## Help

- **Transducers** is reorganized: the `.kbb` first, with a complete small
  example, then the Portuguese file, then `.att` files from elsewhere.
- **New page for the format**: classes, `like=`, words, `form=`, guessing.
- **New pages for `inflect` and `inflections`**, and links from `morph`.
- **Command Line** gets `-MORPH`.
- **Dictionary and `.kbb` pages** say when to use which: a `.dict` for words
  that don't change, a `-morph.kbb` for words that do.
- **New in Current Version** gets the entries.

Every example is run as printed.

## What this leaves out

- **Changes inside a word**, such as *sing*, *sang*. They are written with
  classes whose `root=` starts at the change (`root=-ing`, `end=-ang`), or with
  `form=`.
- **Rules that work on sounds**, as foma has. A language with long chains of
  suffixes, such as Turkish, is still better written there.
- **Editing help in VS Code**, such as a list of all forms of the word under the
  cursor. It would be a good next step.

## Tests

- `tests/morph-kbb`, interpreted and compiled on all three platforms: classes,
  `like=`, `form=`, guessing, order, and each kind of mistake.
- Portuguese, from `.att` to `.kbb` and back: the same readings.
- Startup time and memory with the Portuguese file.

## Decisions

1. The format is as above, with `end=`, `like=` and `form=`.
2. Names end in `-morph.kbb`.
3. It is released with `inflect()`, as 5.1.0.
4. Portuguese, Spanish and English are published as `.kbb` files.
