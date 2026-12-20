# Measured head for headphones

`kemar.hrtf` holds head-related impulse responses measured on a KEMAR dummy
head with normal pinnae: 710 directions, both ears.

> Bill Gardner and Keith Martin, MIT Media Lab, "HRTF Measurements of a KEMAR
> Dummy-Head Microphone", 1994. "This HRTF data is Copyright 1994 by the MIT
> Media Lab. It is provided without any usage restrictions. We request that you
> cite the authors when using this data for research or commercial applications."

The game's copy was baked by `tools/sounds/make_hrtf.py` from the SOFA file
that ships with libmysofa (`share/MIT_KEMAR_normal_pinna.sofa`). The script
resamples to 48 kHz, splits off the time difference between the ears,
diffuse-field equalises the responses and keeps 32 minimum-phase taps per ear.
The engine reads it in `redline/Acoustics.h` (`Hrtf`, `loadHrtf`).
