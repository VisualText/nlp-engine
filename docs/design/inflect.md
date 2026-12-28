# Producing word forms with `inflect()`: design

**Status:** built, for engine 5.1.0. It builds on
[transducers](fst.md) and [readings](readings.md).

A transducer turns *cantaram* into `cantar` + verb + past + third person plural.
`inflect()` runs the same file the other way: from the root and the attributes
to the word.

    inflect("cantar", "pos=verb tense=past person=3 number=plural")   ->  cantaram

Uses: writing correct sentences from extracted facts, expanding a search term to
all its forms, and changing a word to agree with another.

## What I measured

A prototype ran the Portuguese transducer (`pt-morph.att`, 905,570 words)
backwards. I took 6,000 of its words and asked for each one back from its root
and attributes.

| | |
|---|---|
| Readings tried | 8,134 |
| Word was among the answers | 8,134 |
| Steps per request, typical | 114 |
| Steps per request, most | 586 (the engine stops at 100,000) |

So the files that analyze words can also produce them. No second file or index
is needed.

Getting **one** right answer is harder. Two things get in the way.

### 1. A request can fit several readings

`pos=verb tense=present person=1 number=singular` fits *canto* (I sing), and
also *cante*, which is that plus `mood=subjunctive`. In this data the indicative
is marked by having no mood at all. 40% of the requests fit more than one form.

**The rule: the reading with the fewest attributes you didn't ask for comes
first.** With a complete request, the forms that had exactly the requested
attributes came first for all 8,134.

### 2. Different forms have the same attributes

| Data | Attribute sets with more than one form | Example |
|---|---|---|
| Portuguese verbs | 20% | *cantamos*, *cantamo* |
| Portuguese adjectives | 12% | *baixo*, *baixinho*, *baixíssimo* |
| Portuguese nouns | 4% | *casas*, *casinhas*, *casitas* |
| English | 1% | *children*, *childes* |

No rule in the engine can choose between these. The data has to say more:

- **Portuguese verbs.** *cantamo* is the stem used before a pronoun, as in
  *cantamo-lo*. The script that makes the transducer can mark these forms
  `clitic=1`. That leaves 3%, mostly the two imperatives (*razoa*, *não razoes*).
- **Portuguese nouns and adjectives.** The script can mark `degree=diminutive`
  and `degree=superlative` by the ending.
- **English.** Some listed forms are plain mistakes (*childes*, *sticked*). The
  reviewed list `data/words/en-stems.txt` settles 837 of the 1,869 cases.

With such a mark, the rule above puts the ordinary form first. The marks also
help analysis: a rule can match `[reading="degree=diminutive"]`.

## Design

### The functions

| Function | Result |
|---|---|
| `inflect(root, condition)` | The best form, a string. 0 if there is none |
| `inflections(root, condition)` | Array of all the forms that fit, best first, each once |

Both take a transducer's name as an optional third argument, as `morph()` does.
The pair works like `findreading()` and `readings()`.

The condition is written as in `reading="..."`. It can be partial. An empty one
fits every form:

    inflections("cantar", "")               every form of cantar
    inflections("leaf", "number=plural")    leaves, leafs

To change one feature of a word in the text, say what you want in full:

    L("r") = findreading(N(1), "pos=verb");
    S("past") = inflect(strval(L("r"),"root"),
        "pos=verb tense=past person=3 number=singular");

### Order of the forms

1. Fewest attributes that weren't asked for.
2. Lowest weight, if the transducer has weights.
3. The order in the file, so the answer is always the same.

### Which transducers

All that aren't guessers, together. The root is tried as written, then in
lowercase. The result is written as the transducer has it. `strtotitle()` and
`strtoupper()` change its case.

**Guessers are used only when asked for**, with `guess=1` in the condition, and
only if no other transducer has the root:

    inflect("instagramar", "pos=verb tense=past person=3 number=singular guess=1")

This gives *instagramou*. A string can't carry the warning that it is a guess,
so the request has to. The present guesser also has gaps: it was written to
recognize telling endings, and covers 41 of the 71 attribute sets of a regular
*-ar* verb, without *instagramo* (I instagram).

### The dictionary isn't used

A `.dict` or `.kbb` is ordered by word. Finding the forms of a root would mean
reading all of it or keeping a second index. An analyzer without a transducer
gets 0 from `inflect()`.

### Limits and compiled analyzers

1,000 forms or 100,000 steps for a request. As for `morph()`, a loop is followed
once, and compiled analyzers run the same code. Results aren't cached.

*cantar* has 87 readings, so 1,000 leaves room for languages with richer verbs.

## English

There is no English transducer yet. The same script can make one from
`en-full.kbb`. I tried it: 201,835 readings make a 2.7 MB file in 3 seconds.
*go*, *sing* and *box* have all their forms.

It has no comparatives: `en-full.kbb` doesn't link *better* to *good* or
*leafier* to *leafy*. Tokenizing wouldn't change for an analyzer that also has
`en-full.dict`, because that gives every one of those words a part of speech.

## What this leaves out

- **Agreement as a function**, such as "make this adjective agree with that
  noun". `inflect()` is what it would use.
- **Changing only one feature** and keeping the others. Features depend on each
  other: a participle has no person. The caller says what it wants.
- **Phrases.** One root, one word.
- **Derived words**, such as *singer* from *sing*.

## Tests

- `tests/inflect`, interpreted and compiled on all three platforms: complete and
  partial conditions, order, weights, `.tags`, guessers, a missing root, and a
  file whose loops produce endless forms.
- Every reading of the Portuguese and English files, there and back: the word
  must be among the forms for its own root and attributes.

## Work, in order

1. The two functions in the engine, with tests and help.
2. The marks in `gen_pt_fst.py`, and a new `pt-morph.att`.
3. The Portuguese, Spanish and English transducers as [`.kbb` files](morph-kbb.md).

## Decisions

1. `inflect()` gives one string, `inflections()` all forms.
2. Guessers are used only with `guess=1`.
3. The Portuguese transducer has `clitic=1` and `degree=`.
4. The English transducer is made in this step.
