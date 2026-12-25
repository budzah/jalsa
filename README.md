# JALSA جلسة

**A pocket band for Khaleeji music, the music of the Arabian Gulf.**

In the Gulf, a *jalsa* is an evening when friends sit down together and make music. JALSA puts one in your pocket. It is free
firmware for the [M-VAVE FM-1](https://www.cuvave.com/product?id=fm-1), a small synthesizer, and it turns the FM-1 into a whole band: drums, hand
claps and bass, with you on the melody.

Choose a rhythm, press PLAY and join in on the oud, the qanun or one of six other instruments. You don't need to know the music
to start. The keys are already in an Arabic scale, and if you choose another, the band follows you.

**[Play it in your browser](https://budzah.github.io/jalsa/)** · [Cheat sheet (PDF)](docs/CHEATSHEET.pdf) · [Every control](docs/CONTROLS.md) · [How it writes songs](docs/SONG.md) ·
[How the sounds were made](docs/SOUND.md) · [What's new](docs/CHANGELOG.md) · [Report a problem](https://github.com/budzah/jalsa/issues)

![The JALSA home screen: a dhow at sunset, with the Khaleeji rhythm selected](docs/img/home.png)

**Version 0.9 beta.** This version has been tested on a real FM-1. You can download it from
[Releases](https://github.com/budzah/jalsa/releases): the file for the FM-1 ends in `.fwsc`. Please read
[Before you install](#before-you-install) first.

## Your first five minutes

1. Turn **SELECT** to choose a rhythm, then press **PLAY**.
2. Play the keys. **PRESETS** changes your instrument, and **ALGORITHM** changes the scale.
3. Press **SEL** to add more drums. Hold it to take some away.
4. Tap **EDIT** for a drum fill. Hold **SEQ** and the band plays an ending, then stops.
5. Tap **REC**, play something and tap **REC** again. Your phrase now repeats in time with the band.
6. Tap **SEQ** to open the step sequencer. The white keys become the sixteen steps of the beat, and a light runs along them. Touch
   a key to add a stroke or take one away.

## Meet the band

There are ten tracks. They can all play at once, and each has its own volume.

| | Track | What it does |
| --- | --- | --- |
| 1 | **Your keys** | You, playing up to six notes at a time |
| 2 | **Second voice** | Another instrument, playing along with your notes |
| 3 | **Drums** | The rhythm. Its two low drums have a volume of their own |
| 4 | **Claps** | Anywhere from no clappers to eight |
| 5 | **Bass** | Seven sounds to choose from, always in your key and scale |
| 6 | **Accompaniment** | An instrument that plays with the rhythm behind you |
| 7 | **Drone** | One long, low chord |
| 8 | **Loop 1** | A phrase you recorded |
| 9 | **Loop 2** | And another |
| 10 | **Song** | A melody JALSA writes, with verses, a chorus, interludes and an ending |

The loops record the notes you play, not the sound, so they follow along when you change the tempo or the scale. Tracks 2 and 6 to
10 share eight notes between them. If they need more, the oldest note makes way.

## What you can do with it

- **Play nine rhythms:** Samri, Khobeiti, Dosari, Khaleeji rumba, Sawt Arabi, Sawt Shami, Adani, Khaleeji and Dag Alzeer, the sword
  dance of the Al-Baha mountains. Each one comes with three levels of intensity, an intro, a fill, an ending and its own animated scene.
- **Make them your own.** Change any drum, clap or bass note on the lit keys. Hold a step and turn a knob to set how loud it is,
  how often it plays, how many strokes it has and how late it falls. You can also drum a beat in live. The original rhythm is always
  there to go back to.
- **Choose from eight instruments:** oud, qanun, ney, violin, strings, rababa, bell and organ.
- **Play in eleven Arabic scales,** starting on any note, with real quarter tones.
- **Ask for a song.** Hold **ARP** and JALSA writes one in your rhythm and scale. It lasts about four minutes, or it can go on until you
  stop it and answer what you play. Every song has a number, so you can find a good one again.
- **Shape the sound.** Your keys, the song's melody, its answer and the accompaniment each have their own envelope, glide and vibrato.
  The screen draws the curve as you turn the knobs.
- **Add character** with grace notes, trills and tremolo, seven basses, nine drones, echo, room, chorus, tape and a filter.
- **Keep your favourites.** There are 27 setups, one for each key, and they are still there after you switch off.
- **Connect it.** Notes, clock and audio all travel over USB. JALSA can follow your computer's tempo or set it.
- **Use it in English or Arabic.** Hold **HOME** and press **GLO**, turn **SELECT** two clicks, then turn **KNOB1**.

### Words you will meet

| Word | What it means |
| --- | --- |
| Khaleeji | From the Gulf (*khaleej*) |
| Maqam | An Arabic scale with its own way of moving. Some have notes that fall between two piano keys |
| Quarter tone | Half of the smallest step on a piano |
| Tonic | The note the music comes home to |
| Oud, qanun, ney, rababa | A lute, a plucked zither, a reed flute and a one-string fiddle |
| Dum, tak | The low stroke in the middle of a drum, and the bright one at its edge |

## Before you install

**Back up anything you have saved on your FM-1.** JALSA can't read saves from other firmware, and it will write over them. If you go
back to other firmware later, your JALSA saves may be lost in the same way.

While JALSA is in beta, a new version may change how setups are stored. So far, each one has brought the older setups along.

You may hear a short tick if you save while the band is playing.

The easiest way to install JALSA will be the [Firmware Hub](https://thefirmwarehub.com), once it is listed there. Until then, there is a
command-line installer. Connect the FM-1 with a USB cable, then run this in the folder you [cloned](#build-and-test):

    pip install mido python-rtmidi
    python3 base/tools/fm1_install.py PATH/TO/jalsa-0.9-beta.fwsc

Don't unplug the FM-1 while it is writing. To go back to M-VAVE's own firmware, use "Back to official V15" on the Firmware Hub.

<details>
<summary>Technical details</summary>

JALSA keeps its saves in flash at `0xD8000`, `0xDA000`, `0xDC000` and `0xFC000`, two sectors each. The code supports both flash chips
used in the FM-1: Puya P25Q80 (`0x856014`) and UC25HQ80 (`0xB36014`).

</details>

## Help make it better

The rhythms were measured from recordings of people playing them, but no Gulf percussionist has checked them yet. If you play
this music and something sounds wrong, please [say so](https://github.com/budzah/jalsa/issues). Each file in
[`assets/rhythms/`](assets/rhythms/) says what was measured and what was made for JALSA.

## Build and test

    git clone --recursive https://github.com/budzah/jalsa
    cd jalsa
    ./run_tests.sh

Please clone the project rather than downloading it as a ZIP. The ZIP leaves out `base/`, the platform that JALSA runs on.

The tests need a C compiler and Python 3.11 or later, with Pillow built with RAQM for the Arabic lettering. They regenerate the
data, build the simulator and run every check. Each line should say `ok`.

    ./build.sh --host                               # the simulator: app/build/host/jalsa_host
    app/build/host/jalsa_host app/tests/voices.txt OUT_DIR     # the eight instruments as WAV files
    app/build/host/jalsa_host app/tests/screens.txt OUT_DIR    # the nine home screens as PNG files
    python3 tools/budget.py                         # how much flash and RAM is used
    ./build.sh --web                                # the browser emulator (needs Emscripten)
    python3 tools/emu_check.py                      # tests the emulator in headless Chrome
    ./build.sh                                      # the FM-1 package (needs JieLi's toolchain)

GitHub also [builds everything](https://github.com/budzah/jalsa/actions) after each change: the tests, the FM-1 package and the
[page that plays JALSA in the browser](https://budzah.github.io/jalsa/).

## Find your way around

| Path | What's inside |
| --- | --- |
| [`app/engine/`](app/engine/) | The sound engine, in plain C |
| [`app/ui/`](app/ui/) | Everything on the screen |
| [`app/app.c`](app/app.c) | The keys, knobs, buttons and lights |
| [`app/tests/`](app/tests/) | The tests |
| [`assets/`](assets/) | The music and the words: scales, rhythms, instruments, songs, drum recordings and lettering |
| [`tools/`](tools/) | The scripts that turn `assets/` into data, check the result and package it |
| [`docs/`](docs/) | The guides |
| [`site/`](site/) | The page that plays JALSA in the browser |
| `base/` | The platform JALSA runs on, pinned to one version |

You can change a lot without writing code. The scales are in [`assets/maqamat.toml`](assets/maqamat.toml), the songs in
[`assets/songs.toml`](assets/songs.toml) and the words on the screen in [`assets/lettering/words.toml`](assets/lettering/words.toml).
The [rhythms](assets/rhythms/README.md) and the [instruments](assets/patches/README.md) have guides of their own. The scenes are drawn by
[`tools/scenes.py`](tools/scenes.py).

## Licence

JALSA is made by Budzah and is free to use, share and change under the [MPL-2.0](LICENSE) licence. The fonts are under the SIL Open Font
License. [`CREDITS.md`](CREDITS.md) thanks everyone whose work is inside.
