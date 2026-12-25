# The rhythms

One file a tape. `tools/gen_data.py` turns them into `app/data/rhythms.h`; change a line, run `./run_tests.sh`, and
the pattern in the firmware changes.

    D  dum, the low stroke        T  tak, the high stroke
    d  the same, softer           t  the same, softer
                                  k  ka, the other hand's light stroke
    .  nothing                    |  only for the eye

- `steps` is how many places a pulse is divided into; `beat` how many places make a counted beat, and `tempo` how many of
  those a minute it starts at.
- `low`: the big low drum (B) and the one that answers it (M, softer m). `claps`: X, lighter x. `riq`: the jingles, X and x.
  They have lines of their own, the same at every level, and SEL with a key mutes them with their part.
- `light`, `main` and `full` are what SEL steps through. Each is a whole number of cycles of `cycle` places.
- `feel` (may be left out) moves the strokes of each pulse off the even grid: one number a place, in hundredths of a
  place, below 0 for early.
- `accents`: how loud a full stroke is at each place of the cycle, in dB under the loudest.
- `bass_light`, `bass_main`, `bass_full`: the bass, in degrees of the maqam. All of them are ours.
- `status`: `measured` when the strokes' places were measured on recordings of players, `one source` or `two sources` when only a written notation
  says so, `none` when nothing was found: that tape stays silent. `confirmed` is for a percussionist who plays them.
- `source` says what the skeleton rests on, and `ours` whatever JALSA added to it.

How they were measured: the moments at which a recording's low, middle and high bands jump were noted and folded over the rhythm's cycle. No audio was
kept. That gives the cycle, the metre and where the strokes fall; it cannot say which drum a player means, or where he counts one.

No Gulf percussionist has checked them yet. Corrections are welcome.
