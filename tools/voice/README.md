# Mouths for recorded lines

`mouths.py` finds when each sound of a line is said, from the recording and its words, so Teo's mouth can match it.
How to add a take is in [the Audio wiki page](../../docs/wiki/Audio.md). Only recordings of real people: no synthetic voices.

- `cmudict.dict`: the CMU Pronouncing Dictionary, unchanged. Copyright (C) 1993-2015 Carnegie Mellon University.
- `sounds.npz`: what each sound looks like in a spectrum, worked out by `mouths.py train` from 180 lines by two speakers
  (BDL and RMS) of the CMU ARCTIC recordings. Copyright (c) 2003 Carnegie Mellon University; free for any use, commercial
  or otherwise, if the notice is kept. No recording from it is in this repository.

Trained on one of the two and tried on the other, the middle of a sound is within 40 ms of the corpus's own
labels nine times in ten (`mouths.py test`). Both licences in full: `LICENSES.txt`.
