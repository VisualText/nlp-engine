# English word lists

`en-words.txt` is the word list behind the NLP++ spelling and stemming
functions: `spellword`, `spellcorrect`, `spellcandidates`, `strspellcandidate`,
and the engine's internal stemmer. It holds 172,325 lowercase English words,
one per line, ASCII only.

The engine reads it the first time one of those functions runs. It looks for
it next to the NLP++ grammar: `<data>/rfb/spec` → `<data>/words/en-words.txt`.
If the file is missing, the engine prints `[Spelling word list not found: ...]`
once and every spelling lookup finds nothing.

Until engine 4.2.12 the same words were compiled into the engine as generated
C++ arrays (`src/words/word1.cpp` … `word30.cpp`); this file was written from
those arrays and gives identical results (nlp-engine#697).

## Editing

Words are looked up by binary search among the words of the same length, so
**words of the same length must stay in byte order** (plain `strcmp` order,
which is what `LC_ALL=C sort` gives). The simplest way to keep that true is
to keep the whole file sorted by length, then by byte order. Words longer
than 30 characters are ignored.

# Stem exceptions

`en-stems.txt` is used by the NLP++ function `stem`. It lists the words whose
stem the engine's spelling rules can't work out, one `word stem` pair per line,
lowercase:

- irregular forms: `went go`, `children child`
- words the rules would get wrong: `pasting paste` (not `past`)
- words that only look inflected, listed as their own stem: `news news`

`stem` looks here first, then falls back on the rules and `en-words.txt`.
Regular forms such as `running` or `boxes` don't need an entry. The order of
the lines doesn't matter.

The list began as the irregular forms in `en-lemmas.kbb` from
visualtext-files, reviewed by hand. Forms that are just as often a word of
their own (`ground`, `bound`, `rose`, `lay`) are left out on purpose, because
`stem` isn't told the part of speech.
