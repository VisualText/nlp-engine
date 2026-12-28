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
# Mistakes in one written by hand. Only the lines that have them are left out.
cat > "$KB/bad-morph.kbb" <<'EOF'
morphology
  classes
    good: root=-a
      m01: end=-a
      m02: end=a x=1
      m03: x=1
    nohyphen: root=a
      m01: end=-a
    good: root=-b
    round: like=trip
    trip: like=round
    lost: like=nowhere
    clash: like=good root=-b
  words
    ka: class=good
    kb: class=good class=none
    kc
    kd: class
    ke: form=x
      m01: x=1
  other
    x: y=1
EOF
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
K=bad-morph.kbb
want "$K, line 5: expected an ending, as in end=-ei"
want "$K, line 6: expected an ending, as in end=-ei"
want "$K, line 7: root= needs a hyphen before the ending"
want "$K, line 9: there is a class good already"
want "$K, line 10: class round is like itself"
want "$K, line 12: no class nowhere"
want "$K, line 13: root=-b has to end as in good, root=-a"
want "$K, line 16: kb doesn't end in -a, as class good says"
want "$K, line 16: no class none"
want "$K, line 17: kc has no class and no forms"
want "$K, line 18: expected a name, a colon and attr=value pairs"
want "$K, line 20: expected a form, as in form=foi"
want "$K, line 21: expected classes or words, got other"
if [ "$(grep -c "$K, line" "$FIX/logs/run.txt")" != 14 ]; then
  echo "FAIL(morph-bad): 14 mistakes should have been found in $K"; fail=1
fi
# The converter refuses what can't be written as the other kind.
conv() { ! "$NLP" -MORPH "$1" "$2" > "$FIX/logs/conv.txt" 2>&1 && grep -qF -- "$3" "$FIX/logs/conv.txt" \
  || { echo "FAIL(morph-bad): -MORPH $1 $2 should say: $3"; cat "$FIX/logs/conv.txt"; fail=1; }; }
conv "$KB/loop.att" "$KB/x-morph.kbb" 'it accepts endless words'
conv "$KB/good.att" "$KB/x.kbb" 'the name has to end in -morph.kbb'
conv "$KB/nosuch.att" "$KB/x-morph.kbb" "can't open it"
conv "$KB/good.att" "$KB/x.txt" 'expected an .att and a .kbb file'
# And what it converts gives the same analyses and forms: morph-kbb, with its
# pt-morph.kbb as .att files, and then with those as a .kbb again. Endings that
# guess stay in a file of their own.
SRC=.github/workflows/tests/morph-kbb
for kind in att kbb; do
  CONV=$FIX/kb/conv-$kind
  mkdir -p "$CONV/input" "$CONV/logs"
  cp -r "$SRC/spec" "$SRC/kb" "$CONV/"
  cp "$SRC/input/text.txt" "$CONV/input/"
  "$NLP" -MORPH "$SRC/kb/user/pt-morph.kbb" "$CONV/kb/user/pt-morph.att" || fail=1
  rm "$CONV/kb/user/pt-morph.kbb"
  if [ $kind = kbb ]; then
    "$NLP" -MORPH "$CONV/kb/user/pt-morph.att" "$CONV/kb/user/pt-morph.kbb" || fail=1
    rm "$CONV/kb/user/pt-morph.att"
  fi
  "$NLP" -ANA "$CONV" -WORK ./ "$CONV/input/text.txt" > "$CONV/logs/run.txt" 2>&1 || fail=1
  if ! diff <(tr -d '\r' < "$SRC/expected.txt") <(tr -d '\r' < "$CONV/input/text.txt_log/output.txt"); then
    echo "FAIL(morph-bad): a transducer converted to .$kind gives other results"; ls "$CONV/kb/user"; fail=1
  fi
done
if [ "$(grep -c 'Transducer not used' "$FIX/logs/run.txt")" != 8 ]; then
  echo "FAIL(morph-bad): 8 transducers should have been left out"; fail=1
fi
diff <(printf 'a: a\nb: b\nl: l\nmany: 100\n') \
     <(tr -d '\r' < "$FIX/input/text.txt_log/output.txt") || fail=1
grep -qF 'morph: No transducer "nosuch.att"' "$FIX/input/text.txt_log/err.log" \
  || { echo "FAIL(morph-bad): morph() with an unknown name is not an error"; fail=1; }
if [ $fail != 0 ]; then grep -i transducer "$FIX/logs/run.txt" || true; exit 1; fi
rm -rf "$FIX/kb"
echo "[morph-bad] bad transducers are reported and left out, and converted ones give the same results"
