# Measuring an MP3 encoder

How 0229's figures were made (24 December 2026). The scripts keep their own folder's paths: change the one at the top of each.

- `enc.cpp`: floats in, Kalibre's MP3 out. Built with `Source/Framework/Mp3Encoder.cpp` and `Mp3Hearing.cpp` (`-DFLOATS`), or with an older encoder's file alone.
- `make.py`: the nine songs and sounds. `score.py enc-new lamewav k=128,320`: each encoder's score on each, by a listening model of its own, and how far the level at eight pitches is out.
- `beside_studio_pro.py`: Studio Pro's own MP3s, Kalibre's from before, and its new ones.
- `pre.py`: the noise just before sharp starts. `stress.py`: extreme sounds through every rate and way, read by ffmpeg, LAME and Apple's decoder.
