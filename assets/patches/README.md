# Voices

One file per voice. They were fitted to measurements (`docs/SOUND.md`) and tuned; `draft = true` marks one that may still change, and a full release
(one with no `-beta`) is refused while any is a draft.

Each voice is four FM operators.

| Key | Meaning |
| --- | --- |
| `algorithm` | 0 to 7: how the four operators are wired (see `app/engine/fm.c`) |
| `feedback` | 0 to 7, on operator 1 |
| `octave` | -1: it sounds an octave under the keys, as an oud does |
| `gain` | loudness trim in dB, set so every voice is equally loud at D4 |
| `pitch_env` | `cents`: where the note starts; `time`: how fast it arrives |
| `vibrato` | `rate` in Hz, `depth` in cents, `delay` in ms |
| `noise` | breath or pick noise: `level`, `decay`, `sustain`, `colour` (higher is brighter) |
| `chorus` | send, 0 to 127 |
| `body` | heard through the violin's body (`app/engine/fx.c`) |
| `glide` | ms: a song's notes are joined, and slide this fast |
| `drift` | cents: how far the pitch wanders by itself |
| `bite` | the bow's noise as a joined note begins, 0 to 127 |

Per operator: `ratio`, `detune` (cents), `level` (0 to 127, 0.75 dB a step), `attack`, `decay`, `sustain`,
`hold` (the slow decay while a key stays down, 127 holds), `release`, `velocity` (0 to 7), `key_level`
(dB an octave above D4), `key_rate` (0 to 7).

Times are indexes: decay, hold and release fall 60 dB in 1 ms x 2^(index/8), so 64 is a quarter second, 80 a
second and 96 four seconds. Attack rises in 0.5 ms x 2^(index/8).
