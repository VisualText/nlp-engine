#!/bin/bash
# morph-own/check.sh: a large morphology file where every word has a form of its
# own beside those of its class. The words have to share the class, or the file
# loads slowly and words lose their readings (issue #926). The file is written
# here. Run from the repo root: NLP=./bin/nlp bash <this file>
set -eo pipefail
FIX=.github/workflows/tests/morph-own
KB=$FIX/kb/user
rm -rf "$FIX/kb" "$FIX/logs" "$FIX/output" "$FIX/input/text.txt_log"
mkdir -p "$KB" "$FIX/logs"

awk 'BEGIN {
	print "morphology\n  classes\n    adj: pos=adj root=-"
	split("a e i o u", v, " "); split(". m n r s t", c, " ")
	c[1] = ""
	for (i = 1; i <= 5; i++) for (j = 1; j <= 6; j++) {
		n++
		printf("      m%02d: end=-%s%s case=c%d\n", n, v[i], c[j], n)
		}
	print "    verb: pos=verb root=-a\n      m01: end=-o person=1\n      m02: end=-ada tense=past\n      m03: end=-as person=2"
	print "  words"
	k = split("b d f g k l m n p r s t", b, " ")
	for (p = 1; p <= k; p++) for (q = 1; q <= 5; q++) for (r = 1; r <= k; r++) for (s = 1; s <= 5; s++) for (t = 1; t <= k; t++) {
		w = b[p] v[q] b[r] v[s] b[t]
		print "    " w ": class=adj\n      m01: form=po" w " degree=comparative"
		}
	print "    xaza: class=verb class=adj\n      m01: form=gexazt tense=past pos=verb"
	print "    xeza: class=verb\n      m01: form=none person=1\n      m02: form=none tense=past\n      m03: form=xezeno person=3"
	}' > "$KB/big-morph.kbb"

"$NLP" -MORPH "$KB/big-morph.kbb" "$FIX/logs/big.att"
LINES=$(wc -l < "$FIX/logs/big.att")
if [ "$LINES" -gt 10000 ]; then
	echo "FAIL(morph-own): $LINES lines in the .att. The words don't share their class"; exit 1
fi
"$NLP" -ANA "$FIX" -WORK ./ "$FIX/input/text.txt"
if ! diff <(tr -d '\r' < "$FIX/expected.txt") <(tr -d '\r' < "$FIX/input/text.txt_log/output.txt"); then
	echo "FAIL(morph-own): output differs from expected"; exit 1
fi
rm -rf "$FIX/kb" "$FIX/logs/big.att"
echo "[morph-own] words with forms of their own share their class ($LINES lines), and keep their readings"
