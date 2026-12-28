The transducers in `../kb/user` were made from these files:

    foma -f verbs.foma      # verbs.att, verbs-guess.att
    foma -f nouns.foma      # nouns.txt, then through HFST for its spelling of the format:
    hfst-txt2fst nouns.txt | hfst-fst2txt > nouns.att

HFST wants a blank written `@_SPACE_@`, so change it in `nouns.txt` first. In
`nouns.att`, the arc `0 3 s f` was then given the weight 2, so that the readings
of *foi* come in order of weight: *ir* before *ser*.
