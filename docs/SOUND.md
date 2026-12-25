# How the instruments were taken apart and rebuilt

The instruments were measured on recordings and built again: the oud and the qanun as strings, the others as FM voices.

## What the research says

- **A plucked instrument is three convolutions**: the pluck, the string, the body. They may change places, so the body
  can be folded into the pluck once, beforehand, and the string then costs a delay line and a small filter. This is
  commuted waveguide synthesis (Smith; Karjalainen, Valimaki, Tolonen). It is how convolution fits on an FM-1: a
  running convolution with a body's response would not.
- **The decay is what the ear checks**: a string whose overtones die at the wrong speed sounds unnatural even when its
  spectrum is right (Helsinki University of Technology's listening tests).
- **FM can be fitted to a real tone by search**: Horner, Beauchamp and Haken (1993) did it with a genetic algorithm. Here
  a related method, CMA-ES, does the same job on the four operators the engine has.

Sources: J. O. Smith, "Digital Waveguide Architectures for Virtual Musical Instruments" and "Virtual Acoustic Musical
Instruments"; "Four Decades of Digital Waveguides", arXiv 2604.12878; Valimaki and Tolonen, ICMC 1997; Jarvelainen and
Tolonen, "Perceptual Tolerances for Decay Parameters in Plucked String Synthesis"; A. Horner, "Spectral Matching of
Musical Instrument Tones" (1993). No study of the oud's own body was found: it was measured.

## What was measured

| Voice | From | Method | How close (overtone levels, error in dB) |
| --- | --- | --- | --- |
| Oud | Decay: its six open strings, three plucks each. Balance: three taqsims | String | 5 in each band from 125 Hz to 5 kHz |
| Qanun | Plucks at five pitches, two instruments | String | 1.2 on the averaged spectrum |
| Ney | Eleven notes of two neys | FM | 6.2 note by note |
| Kaman | Eleven notes of a solo violin (VSCO 2 CE, CC0), up to 24 overtones | FM through a body | 4.0 note by note |
| Strings | Ten notes of a violin section (VSCO 2 CE, CC0), up to 24 overtones | FM through a body | 3.2 note by note |
| Rababa | Twelve held notes of two players | FM | 2.1 note by note |
| Basses | Nothing: set by reasoning, for a small speaker | Five strings over a sine; two sines, one turning the other's phase; two saws and a filter | |
| Bell, organ | Nothing: made by hand | FM | |

The two kinds of number are not comparable: the strings' is an average over notes, the FM voices' is each note, weighted
to what is loud. No audio of the recordings was kept (`CREDITS.md` names them); what is in the repository are levels and decay rates. They are compressed recordings made in rooms, with unknown
microphones, so the room and the microphone are in the numbers too.

## The violin and the strings

The two bowed voices were built from what a bow and a wooden body do, and compared with recordings:

| | Recordings | JALSA |
| --- | --- | --- |
| Between two notes of a melody | Falls 1 to 3 dB (middle values of six excerpts) | Falls 2.5 dB, 9 on a repeated note |
| The way to the next note | Often a slide, 40 to 70 ms | A slide of 50 ms on one note in four, a quick one on the rest |
| Vibrato | 4.5 to 5.8 Hz, 15 to 30 cents | 5.2 Hz, 22 cents, and the pitch wanders 7 cents by itself |
| Strings above 1.5 kHz | 13 to 22 dB under the strongest overtone, at D4 | 11 to 18 dB under |
| Strings, to 80 % of full | A section swells: 0.2 to 1.1 s | 0.1 s: a song's notes last 0.23 s |

The method is the published one. An FM string has its carrier and its modulators at whole ratios, an edge that is brightest as the bow bites and then
settles, and a small random vibrato over the regular one: W. Schottstaedt, "The Simulation of Natural Instrument Tones using Frequency Modulation with a
Complex Modulating Wave" (Computer Music Journal, 1977), and his fm-violin. What FM lacks is the wood. A violin's body colours by pitch and not by
overtone, so four resonances (530, 1,032, 2,253 and 4,081 Hz, 7 to 8 dB) stand after the voices, one body for all the violins of a side. The voices and
the body were searched for together. On playing: Maqam World and others describe the Arab violin by its slides, trills, wide vibrato and double stops.

The excerpts were nine of 22 to 25 seconds, from seven recordings of solo violin, Gulf and Eastern; six could be followed well. No sound and no melody was kept. The slides are the least certain figure: few of them could be followed from end to end.
The ney and the rababa join a melody's notes the same way. The oud, the qanun, the bell and the organ do not.

## What is not there

- The oud's overtones above 3.5 kHz die too fast: the loop has one filter, and the measured law has two bends.
- No sympathetic strings. The oud slides and repeats a note only when you ask it to (the envelope page, the ornaments).
- The kaman's overtones are a Western violin's. How it moves is measured on violins played the Arab way, its colour is not.
- The tests prove tuning, decay and level, not that a player would call it an oud.

## Changing it

`assets/strings/*.toml` holds the body, the decay, where the string is struck and how far apart a course's strings are;
`assets/patches/*.toml` the FM voices. `tools/gen_strings.py` turns the first into the pluck table and each note's
filter. `app/engine/string.c` is the string.
