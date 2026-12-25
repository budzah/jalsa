# Credits

JALSA is made by Budzah. Everything in it that comes from someone else is listed here, with its licence. Thank you to all of them.

| What | From | Licence |
| --- | --- | --- |
| The platform layer, the host simulator, the build tools (`base/`, a git submodule) | [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and contributors, at `290bd39` | MPL-2.0 |
| Chip and board support, the update loader (`base/bsp/`) | [felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments), at `033f827` | MPL-2.0, with two Apache-2.0 files from JieLi (`base/bsp/LICENSING.md`) |
| `assets/fonts/ArefRuqaa-Bold.ttf`, version 1.008 | [Aref Ruqaa](https://github.com/alif-type/aref-ruqaa) by Abdullah Aref and Khaled Hosny, at `fa889cb` | SIL Open Font License 1.1 (`assets/fonts/OFL-ArefRuqaa.txt`) |
| `assets/fonts/Lalezar-Regular.ttf`, version 1.004 | [Lalezar](https://github.com/BornaIz/Lalezar) by Borna Izadpanah, at `238701c` | SIL Open Font License 1.1 (`assets/fonts/OFL-Lalezar.txt`) |
| The page that plays JALSA in the browser: the FM-1 drawn on it, its controls and its sound (`base/web/emu/`), with JALSA's own look, cards and words (`site/`) | fm1-base, as above | MPL-2.0 |
| On that page, the screen put in words for a screen reader (`words.js`) | [fm1-reader](https://github.com/charlesvestal/fm1-reader) by Charles Vestal | MIT (`site/LICENSE-fm1-reader.txt`) |
| On that page, the Barlow typeface (`base/web/fonts/`) | The Barlow Project Authors | SIL Open Font License 1.1 |
| `.github/workflows/release.yml` | fm1-base's template workflow, with JALSA's names; it calls the Firmware Hub's shared builder, [zvenson/fm1-build](https://github.com/zvenson/fm1-build) | MPL-2.0 |

The firmware contains no font. It contains pictures of words, drawn from these two typefaces when it is built.

The instrument itself, its sound engine (`app/engine/`), its panel (`app/app.c`), its screen (`app/ui/`) and everything in
`assets/` except the typefaces and the drum recordings below, were made for JALSA.

There are no cassette covers, label logos, song titles or lyrics in this repository, and no recordings except the drums and claps
below.

## Recorded drums and claps

`assets/kit/` is built by `tools/make_kit.py` from two libraries by Versilian Studios, both under CC0 1.0: the Versilian
Community Sample Library, https://github.com/sgossner/VCSL (commit c1ea7bc: darbuka, frame drums, claps), and VSCO 2
Community Edition, https://github.com/sgossner/VSCO-2-CE (low drums, jingles, and the giant drum struck with sticks that stands for the zir). Layered, tuned, filtered, made mono and resampled.

The loop previews on https://darbakati.com/khaleeji/ were measured as a reference (strokes' places, spectrum, width, peaks). They are
commercial products, and none of their sound is here, whole or in part.

## Rhythm notations

The strokes of the traditional rhythms in `assets/rhythms/` were read from these pages. None of their text, pictures or recordings are in this repository.

- Alper Kekec's darbuka patterns, published by Oscar van Dillen: https://www.oscarvandillen.com/projects/world_music/darbuka_patterns/
- "Middle Eastern Rhythms, part 1", a list by the blog "please don't leave the drums"
- https://babayagamusic.com/Music/oriental-dance-rhythm-diagrams-and-descriptions.htm
- https://dubsahara.wordpress.com/rhythms/4-4/rumba/
- https://playdarbuka.com/

Where the strokes fall was then measured on public recordings of players: khalijipercussion (Tarek Yamani and Rony Afif's players), Abdulhamid
Al-Saqr, X Art Studio, Oriental Sound Style, Rhythm For Everybody, Solo Studios, K7ELAN, Salem Al-Ras, Karim Al-Iraqi and Artem Uzunov, and several
of the bands that play Dag Alzeer. None of their audio is in this repository.

## Measured instruments

The kaman and the strings were fitted to recordings of VSCO 2 Community Edition, https://github.com/sgossner/VSCO-2-CE
(CC0). The oud was measured on Tapadum Music Store's tuning video and three taqsims, the qanun on lessons by izif and Sala Muzik, the ney and the
rababa on public recordings, among them Abu Yasser's. None of their audio is in this repository.
