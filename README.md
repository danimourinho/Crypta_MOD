# Crypta for MOD

A mono LV2 port of [Crypta](https://github.com/basilica-audio/Crypta), the three-band bass processor by Yves Vogl / Basilica Audio, for the MOD Dwarf, Duo X and Duo. Ported by HLG Audio Labs. It is a modified version, not an official Basilica Audio release.

![Crypta on MOD](images/1-crypta-full.jpg)

The lows stay clean under their own compressor while the mids and highs are driven separately. A noise gate, a low-band growl, a 4-band EQ, four modelled bass cabinets and a safety clip are built in, along with the original's 12 factory presets and its animated plate.

## Install

Connect the MOD over USB, open https://builder.mod.audio/buildroot in Chrome, upload [`crypta.mk`](crypta.mk) without renaming it, wait for the build and click Install.

## Your own impulse responses

1. Upload them to "Speaker Cabinets IRs" in MOD's file manager.
2. Click the cabinet's name on the plate, under CABINET, and pick the file. That also switches the cabinet on.

![The cabinet picker](images/4-cabinet-picker.jpg)

WAV and AIFF files work, at any sample rate and 8 to 32 bits (AIFF 16 and up). FLAC doesn't. Of a stereo file, the left channel is used. Up to 171 ms is used, with a fade at the end; longer files are shortened. Every cabinet plays at the same loudness, so switching between them compares their tone. The file is saved with the pedalboard. A file that can't be read leaves the last one playing.

## What differs from the original

- **Mono.** The original is stereo.
- **Your own cabinets.** The original's engine can hold a file but its plate has no way to pick one. Here, click the cabinet's name on the plate. See below.
- **Drive engine changes** let the new engine settle for about 40 ms and fade in over 20 ms, which avoids a click.
- **Cabinet level** is the same at every sample rate. The original's shifts with the rate. At 48 kHz, which MOD uses, they agree.
- **Four needles.** The plate has the original's input and output meters, plus the gate and compressor needles (GATE and COMP) that Crypta had before its photoreal plate. Those rest at 0 and swing left as the gate or compressor pulls the level down.
- **Glowing tubes.** They follow the output level; on the original they are a still picture. The browser does the drawing.
- **Plate.** Knobs turn around their true centre, three groups of labels moved a little so that they no longer collide, and lettering is slightly larger. As in the original, the drive engine, growl, high bias and the finer gate and compressor settings aren't on the plate: they are in the plugin's settings.
- **Delay.** 61 samples (1.3 ms), as in the original. MOD doesn't compensate for it, so a parallel dry path will be 1.3 ms ahead. Bypass keeps the same delay.

## Tested so far

Version 1.0 has been played on a MOD. Version 1.3 passes the offline tests but hasn't been confirmed on a unit yet, and no CPU reading has been taken on any of the three.

## Accuracy

Each setting was rendered through this port and through the original's code with the same bass-like signal at 48 kHz. The difference is 57 dB or more below the signal for all 12 presets, and between 58 and 79 dB below for the individual sections. Clipping 24 dB too hard into the safety clip leaves 47 dB.

## Layout

This fork holds only the MOD port. The original plugin, for desktop, is at [basilica-audio/Crypta](https://github.com/basilica-audio/Crypta), and its files are still in this repository's history.

- `plugins/crypta/` DSP and the LV2 shell. `Crypta.hpp` shows the signal path; nothing but `CryptaPlugin.cpp` depends on DPF.
- `scripts/parameters.py` the one list of controls. `make_parameters_hpp.py`, `make_ttl.py` and `make_face.py` generate the C++ table, the TTL with presets, and the face from it. `render_face.py` makes the screenshot, and `make_dsp_data.py` the filter taps and cabinets.
- `artwork/`, `fonts/`, `presets/` copied unchanged from the original, plus `artwork/hlg_logo.png`, HLG Audio Labs' logo.
- `tests/` run through the [MOD plugin playbook](https://github.com/Kiwooky/MOD-plugin-playbook), whose checkout this takes:

```sh
scripts/check.sh <playbook>
```

That also writes `dist/crypta.mk`; the `crypta.mk` in this folder is a copy of it. Raise the version in `CryptaPlugin.cpp` and `make_ttl.py` before every new upload.

## Licence

GNU AGPL v3, like the original ([LICENSE](LICENSE)). Cabinet responses are CC0 ([text](CABINETS-CC0-1.0.txt)). EB Garamond is under the SIL Open Font License ([text](fonts/OFL-EBGaramond.txt)). `tests/lv2host.c` is the playbook's (MIT, New Horizon Electronics and contributors) with file loading added.
