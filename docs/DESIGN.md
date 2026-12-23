# Orbitz: design notes

## Where the idea comes from

A Discord member asked (2026-12-21) for a set of classic tape-studio sound-design tools.
Orbitz is our take on one idea: a virtual source moving around a listener: its speed gives the pitch bend, its distance the level.
The code, numbers, programs and drawings are our own.

## Ours

- Speed runs from 0.01 to 40 Hz and the direction is the **Reverse** switch.
- Channel separation and phase are one control, **Width**: ears at -/+ 0.12 units and the right channel's orbit up to a
  quarter turn ahead. Each input channel is its own source.
- Added: **Size** (1 to 50 m per unit), **Air** (one-pole low-pass, cutoff 20 kHz / (1 + 8 x Air x d^2)), and the
  shapes Ellipse (half as tall), Eight, Line and Drift (a quadratic B-spline through random points in the circle, one
  new point per turn at Speed).
- Delay = d x Size / 343 s x Doppler, plus 2 samples. d is the distance from ear to source with a soft floor:
  sqrt(dx^2 + dy^2 + 0.05^2).
- Gain = (1 + a x 0.467) / (1 + a x d^2), at most 2, with a = Distance x 2. 0.467 is the mean d^2 of the default orbit,
  so the default sits at unity; a source nearer than that is louder, farther is quieter.
- Smoothing: the pad's position goes through two one-poles (95 % of the way after Follow, never faster than 15 ms
  each); Radius, Doppler, Distance, Size, Width, Air and the shape crossfade use 40 ms. Delay and gain are computed
  once per block of at most 32 samples and ramped linearly; the delay line is read with cubic interpolation.
- Delay line: 0.6 s per channel; the longest the controls can ask for is about 0.43 s.
- Very high Speed with a large Size moves the read point faster than the sound was written: it aliases. That is left
  in as part of the effect.
- All program values are our own.

## The Lab shell (shared by the eight tools)

`src/lab_shell.h`: Level, the tool's twelve controls, Mix, Glide, Wander. Glide is a timed morph between presets: three or more controls changing in one block is taken as a preset pick and morphs over the new preset's
Glide time; a single knob never glides. Wander drifts the pad's two controls only.
The wet signal passes a soft ceiling just under full scale; a non-finite or runaway block resets the engine.

## Threads

None of our own. `prepare()` / `reset()` raise flags; `process()` does the work. The only host call from the audio
thread is the short report after a preset pick (`gc_preset_report.h`).

## The panel (0.2.0)

The owner asked for Strataz's white panel and its knobs, with colour coding (2026-12-22). `tools/lab_geom.py` places
everything, `lab_paint.py` prints the panel, `lab_plates.py` renders it in Blender (`tools/chassis/`), `lab_skin.py` adds
what moves. Columns A, B and C each have a colour: title tab, read-outs and lit key; column D is neutral on every tool.
A switch is a key cap that lights in its column's colour, with a lamp beside the word. The pad's picture is a drawing of
what the two pad controls do, not a meter; only the puck moves. The pad is 332 x 508 pixels (640 x 500 in 0.1.0).
