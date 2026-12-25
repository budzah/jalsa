# The song: where its melody comes from

Hold ARP and JALSA writes a song. It is put together from what is written about maqam and Gulf song, and from what was measured on recordings.

**The maqam says which notes, the rhythm says when, the form says in what order.** Nothing is drawn by lot but which of the maqam's phrases a song
takes; it keeps them to its end, so that the chorus comes back as itself.

| | Decided by | File |
| --- | --- | --- |
| Where a phrase starts, where it rests, how it comes home | The maqam | `assets/songs.toml` |
| Where its notes fall, and the gap the lazima fills | The rhythm | `song_a`, `song_b`, `song_theme` in `assets/rhythms/` |
| Way in, chorus, lazima, verse, ending | The form | `app/engine/seq.c` |

## What the sources say, and what was made of it

| Source | Says | Here |
| --- | --- | --- |
| Study of al-Mougy's instrumental interludes, Helwan University (mandumah 1109187) | A song opens with music in its own maqam, to prime singer and listener. A lazima lets the singer breathe, and links, prepares or completes | The song starts with the lazima's theme. In every phrase a short answer by another instrument fills the gap and hands over to the next note |
| S. Abu Shumays, *Maqam Analysis: A Primer* (Music Theory Spectrum 35/2, 2013) | Each jins has its own second centre and the notes under its tonic: Rast's is the fifth, Bayati's the fourth; Saba's strongest is the sixth | `rest` for each maqam; the verse of Saba climbs to its sixth |
| N. Rohana, *'Ud Taqsim as a Model of Pre-Composition* (Leiden, 2021) | Ascending maqamat go tonic, dominant, octave, and close by coming down to the tonic | Chorus between the tonic and the rest, verse up to the octave, ending down to the tonic |
| Researchcatalogue 1053899 | Hijaz stays between its root and its ghammaz first; Sikah and Huzam rest on the third (and the sixth) | `rest = 3` for both |
| S. H. al-Balushi, melodic features of Kuwaiti folk songs (Jordan Journal of the Arts 5/1, 2012; read in its abstract) | Few notes of the maqam, mostly one jins; stepwise runs of three or four notes; leaps few, no wider than a fifth | The melody goes by step between the notes of its phrase |
| Doctoral portfolio on Kuwaiti song for piano, White Rose eTheses 38603 | Very short themes, often repeated; the melody syncopated against the iqa' | The chorus is one phrase and its answer, twice; the rows lean on the drums' off-beats |
| A. al-Masaud's public analyses of Saudi and Gulf songs of the 1980s and 1990s | A lazima can come to rest on a note of tension and wait for the singer; lazimat that start with quick notes; a song in Nahawand that goes to Bayati on its fifth and comes back; a melody that opens with the leap from the tonic to the fifth | The chorus is sung twice: the first time it ends a step from home, the second time on the tonic. Some songs answer with two quick notes. One opening of four is a leap. The last verse visits a second maqam |
| Newspaper studies of the Saudi song's composers (Al-Madina, Al-Riyadh), and an interview with one of them (Al-Bayan, 2003) | Verses that are not alike; music that weighs as much as the voice; one chorus and one verse are enough today, listeners tire of repetition | No verse has the melody of the one before it. The short form has one of each |
| Maqam World, on the dulab | A very short piece that presents a maqam before a song | The length and the job of the theme |

## Measured on recordings

Nine Saudi and Kuwaiti songs, played on an oud alone, were followed for pitch, eleven excerpts of 26 to 32 seconds. No sound and no melody was kept,
only counts. Octaves are folded in eight of them.

| | On the recordings, the middle one (lowest to highest) | JALSA's songs |
| --- | --- | --- |
| A note that says the last one again | 40 % (25 to 61) | 27 % |
| By step | 43 % (13 to 49) | 53 % |
| By a third | 14 % (4 to 32) | 16 % |
| A usual note lasts | 0.24 s | 0.23 s |
| Notes held long, or a breath | 10 % (5 to 14) | 5 % |
| Phrases that end on a note said twice | 43 % (0 to 67) | 32 % |
| Notes in a phrase | 9 (5 to 50) | 10 |

So a phrase says its notes again, lands and often repeats its last note, and breathes after a question.
A plucked note struck twice counts as said again, so the first figure is a little high for a singer. One player's hands are in all of it.

## The long form and the endless one

The long form is made
of rounds, each the interlude, a verse of two couplets and the chorus, as many as end by about four minutes at the tempo it starts at. In the middle
the players have a turn of their own. The second couplet of the last verse visits the second maqam; the chorus comes twice, and the ending.

The first two verses are the maqam's own lines. Every later one is grown from them: the first and the last note are kept, so that it still belongs to
the maqam, and the notes on the way go up or down a step, with no leap wider than a fifth.

The endless form is the same rounds without the last. Every three rounds it takes another chorus, and once in three the players' turn and the visit
come by. The player's last notes, on the maqam's nearest ones, become the next verse's question. This form, the growing and the listening are ours.

## What is ours

No open collection of Gulf melodies was found, and no source that ties a maqam to a Gulf rhythm: any maqam goes with any rhythm here. The phrases
in `assets/songs.toml` and the rows of places are JALSA's own, written to these rules. They quote no melody. Any line can be
changed: the notes are degrees, 1 the tonic, 8 its octave, `7-` the note under it.

The last verse of a song visits a second maqam on the same tonic (`visit` in `assets/songs.toml`, each with its source or marked ours), and its answer
brings the melody home. Its quarter tones are its own, whatever the panel's tuning has on those keys. Settings of the song's page turn it off.

No melody, title or singer is quoted here or in the firmware; what was taken from the composers is how a song is put together.

`app/tests/seq_check.c` holds every maqam on every rhythm to the rules: rests in the right place, mostly by step, no note off the rhythm's rows, the last note the tonic.
