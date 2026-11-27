"""Render an original, seamless River Valley score to stereo PCM."""

import math
from pathlib import Path
import sys
import wave

import numpy as np


RATE = 48_000
BEAT = .75
BARS = 32
FRAMES = round(RATE * BEAT * 4 * BARS)
mix = np.zeros((FRAMES, 2), dtype=np.float32)
rng = np.random.default_rng(20261124)


def note(when, pitch, seconds, volume, pan, instrument):
    t = np.arange(round(seconds * RATE), dtype=np.float32) / RATE
    frequency = 440.0 * 2.0 ** ((pitch - 69) / 12)
    phase = math.tau * frequency * t
    if instrument == "key":
        tone = (np.sin(phase) + .21 * np.sin(phase * 2.003) * np.exp(-t / .34)
                + .10 * np.sin(phase * 3.009) * np.exp(-t / .19)
                + .22 * np.sin(phase * .9985))
        env = np.minimum(t / .009, 1) * (.66 * np.exp(-t / .34) + .34 * np.exp(-t / 1.18))
    elif instrument == "pluck":
        tone = np.sin(phase) + .24 * np.sin(2.006 * phase) + .095 * np.sin(3.014 * phase)
        env = np.minimum(t / .011, 1) * np.exp(-t / .27)
    else:
        tone = np.sin(phase) + .31 * np.sin(2 * phase) * np.exp(-t / .18)
        env = np.minimum(t / .015, 1) * np.exp(-t / .48)
    gain = volume * env * np.minimum((seconds - t) / .14, 1)
    frame = round(when * RATE)
    indices = (np.arange(len(t)) + frame) % FRAMES
    mix[indices, 0] += tone * gain * math.sqrt((1 - pan) * .5)
    mix[indices, 1] += tone * gain * math.sqrt((1 + pan) * .5)


chords = [
    (43, (55, 59, 62, 66, 69)),   # Gmaj9
    (40, (55, 59, 62, 66, 67)),   # Em9
    (36, (55, 59, 62, 64, 67)),   # Cmaj9
    (38, (54, 57, 59, 64, 66)),   # D6/9
    (47, (54, 57, 62, 64, 66)),   # Bm7
    (40, (55, 59, 62, 66, 69)),   # Em11
    (36, (52, 55, 59, 62, 64)),   # Cmaj9
    (38, (55, 57, 60, 64, 67)),   # Dsus
]
motif = [
    (74, 71, 69), (71, 67, 66), (67, 71, 74), (76, 74, 69),
    (74, 69, 66), (67, 71, 76), (74, 71, 67), (69, 67, 66),
]
turn = [
    (79, 76, 74), (76, 74, 71), (74, 71, 67), (69, 76, 78),
    (78, 74, 69), (71, 74, 76), (76, 74, 71), (69, 67, 66),
]

for bar in range(BARS):
    root, chord = chords[bar % len(chords)]
    start = 4 * BEAT * bar
    for offset, index in ((0, 0), (.48, 2), (1.0, 1), (1.65, 4), (2.22, 3), (3.02, 1), (3.50, 2)):
        note(start + BEAT * offset + rng.uniform(-.011, .011), chord[index], 1.75,
             .058 * rng.uniform(.80, 1.12), -.28 + .14 * index, "key")
    note(start, root, 1.46, .064, -.08, "bass")
    note(start + 2.02 * BEAT, root + (7 if bar % 4 in (2, 3) else 12), .95, .041, .10, "bass")
    line = (turn if 16 <= bar < 24 else motif)[bar % 8]
    if bar >= 4:
        for offset, pitch, level in zip((.24, 1.50, 2.86), line, (.080, .073, .052)):
            note(start + BEAT * offset + rng.uniform(-.012, .012), pitch, 1.37, level, .24, "pluck")
    if 8 <= bar < 25:
        note(start + 3.29 * BEAT, chord[3] + 12, .99, .029, -.48, "key")

# Short diffuse stereo reflections wrap through the start of the loop.
direct = mix.copy()
for delay, gain in ((.061, .14), (.113, .09), (.173, .075), (.239, .054), (.337, .030)):
    mix += gain * np.roll(direct[:, ::-1], round(RATE * delay), axis=0)
# Taper the sample boundary for a quiet restart after engine compression.
ramp = np.sin(np.linspace(0, np.pi / 2, round(RATE * .018))) ** 2
mix[:len(ramp)] *= ramp[:, None]
mix[-len(ramp):] *= ramp[::-1, None]
mix *= .36 / max(float(np.max(np.abs(mix))), .001)
output_path = Path(sys.argv[1])
output_path.parent.mkdir(parents=True, exist_ok=True)
with wave.open(str(output_path), "wb") as output:
    output.setparams((2, 2, RATE, 0, "NONE", "not compressed"))
    output.writeframes(np.round(mix * 32767).astype("<i2").tobytes())
