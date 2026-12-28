#!/bin/bash
# morph-bad/check.sh: transducers that can't be used are reported and left out,
# and ones that could run forever don't. The files are written here, since most
# are one line. Run from the repo root: NLP=./bin/nlp bash <this file>
set -eo pipefail
FIX=.github/workflows/tests/morph-bad
KB=$FIX/kb/user
rm -rf "$FIX/kb" "$FIX/logs" "$FIX/output" "$FIX/input/text.txt_log"
mkdir -p "$KB" "$FIX/logs" "$FIX/input"

printf '0\t1\ta\ta\n1\n' > "$KB/good.att"
printf '\xef\xbb\xbf0\t1\tb\tb\r\n1\r\n' > "$KB/crlf.att"	# A Windows editor's.
printf 'not a transducer\n' > "$KB/text.att"
printf '0\t1\ta\n1\n' > "$KB/short.att"
printf '0\t1\ta\ta\n' > "$KB/nofinal.att"
: > "$KB/empty.att"
printf '0\t1\t@P.CASE.X@\t@P.CASE.X@\n1\n' > "$KB/flags.att"
printf '0\t1\t@_UNKNOWN_SYMBOL_@\ta\n1\n' > "$KB/unknown.att"
printf '0\t1\ta\ta\n1\t2\t+V\t@0@\n2\n' > "$KB/tag.att"
printf '0\t1\ta\ta\n1\n' > "$KB/tagline.att"
printf '+V pos\n' > "$KB/tagline.tags"
# Loops that read no letter: the first can add x forever.
printf '0\t1\tl\tl\n1\t1\tx\t@0@\n1\n' > "$KB/loop.att"
# 2^40 ways through one word.
{ printf '0\t1\tm\tm\n'
  for i in $(seq 1 40); do
    printf '%d\t%d\tx\tm\n%d\t%d\ty\tm\n' "$i" $((i + 1)) "$i" $((i + 1))
  done
  printf '41\n'; } > "$KB/many.att"
printf 'a b l %s' "$(printf 'm%.0s' $(seq 1 41))" > "$FIX/input/text.txt"

if command -v timeout > /dev/null; then LIMIT=(timeout 60); else LIMIT=(); fi
"${LIMIT[@]}" "$NLP" -ANA "$FIX" -WORK ./ "$FIX/input/text.txt" > "$FIX/logs/run.txt" 2>&1
fail=0
want() { grep -qF -- "$1" "$FIX/logs/run.txt" || { echo "FAIL(morph-bad): not reported: $1"; fail=1; }; }
want 'text.att, line 1: expected a state number'
want 'short.att, line 1: expected: from, to, upper symbol, lower symbol, weight'
want 'nofinal.att: it has no final state'
want 'empty.att: it has no final state'
want 'flags.att, line 1: flag diacritic @P.CASE.X@ is not supported'
want 'unknown.att, line 1: "any letter" on the analysis side'
want 'tag.att: no translation in tag.tags for: +V'
want 'tagline.tags, line 1: expected a tag and attr=value pairs'
want 'Transducer many: Too many analyses'
if [ "$(grep -c 'Transducer not used' "$FIX/logs/run.txt")" != 8 ]; then
  echo "FAIL(morph-bad): 8 transducers should have been left out"; fail=1
fi
diff <(printf 'a: a\nb: b\nl: l\nmany: 100\n') \
     <(tr -d '\r' < "$FIX/input/text.txt_log/output.txt") || fail=1
grep -qF 'morph: No transducer "nosuch.att"' "$FIX/input/text.txt_log/err.log" \
  || { echo "FAIL(morph-bad): morph() with an unknown name is not an error"; fail=1; }
if [ $fail != 0 ]; then grep -i transducer "$FIX/logs/run.txt" || true; exit 1; fi
rm -rf "$FIX/kb"
echo "[morph-bad] bad transducers are reported and left out"
