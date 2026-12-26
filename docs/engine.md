# The engine

This page describes what `engine/` computes. It is plain C++20 with no dependency on JUCE. The reasons behind each choice are in the [decision records](adr/) (in French).

## Signal path

```mermaid
flowchart LR
  in([Input]) --> gate[Input gate]
  gate --> pre[Pre-delay]
  pre --> swell[Swell taps]
  swell --> diff[Diffusers]
  diff --> lines[16 delay lines]
  lines --> heard((Line outputs))
  lines --> loop["Gain, Swirl, shelves, Heat"]
  loop --> matrix[Feedback matrix]
  matrix --> lines
  heard --> sum((+))
  swell -. reverse Shape .-> sum
  sum --> sweep[Sweep] --> cuts[Low cut, High cut] --> width[Width] --> guard[Guard] --> mix((Mix))
  in --> mix
  mix --> output[Output] --> out([Output])
```

The dry signal goes straight to Mix: it is never delayed or filtered. Everything is computed sample by sample. Parameters are read once per block and smoothed. All memory is reserved in `prepare()`.

In the formulas below, a percentage is written as a share from 0 to 1.

## Delay lines: Size and Spread

There are 16 lines. Even lines take and give the left channel, odd lines the right one. The length of line $i$ is

$$T_i = \text{Size} \cdot 12^{-\text{Spread} \cdot u_i}$$

where $u_i$ is a fixed set of positions from 0 to 1, slightly jittered so that the lines do not form a regular pattern. At Spread 0 all lines last Size, which gives a clean echo. At Spread 100 % the shortest lasts Size / 12.

A change of Size or Spread does not slide the pitch: a second read position fades in over 50 ms.

## Decay

After each pass, line $i$ is multiplied by

$$g_i = 10^{-3\,T_i / \text{Decay}}$$

so that every line loses 60 dB in the same time.

**Low decay and High decay** shorten the bands below 250 Hz and above 4 kHz with a second-order shelf in each line. For a percentage $p$, the shelf cuts, in dB,

$$c_i = 60 \cdot \frac{T_i}{\text{Decay}} \left( \frac{1}{p} - 1 \right)$$

limited to 100 dB. A shelf only ever cuts, so it cannot make the loop unstable.

## Feedback matrix: Density

The 16 outputs are mixed by four stages of 2×2 rotations, a butterfly like the one of a Hadamard transform. The angle is

$$\theta = \frac{\pi}{4} \cdot \text{Density}$$

The matrix is orthogonal at every angle, so it neither adds nor removes energy. At 0 it is the identity and each line only feeds itself. At $\pi/4$ every line feeds all the others.

## Input diffusion

Each channel goes through four Schroeder all-pass filters in series. Their delays differ slightly between left (0.74, 1.97, 4.03 and 7.97 ms) and right (0.78, 2.04, 4.15 and 8.12 ms). Their coefficient is $0.5 \cdot \text{Density}$, and an equal-power crossfade brings them in. At Density 0 the input comes out bit for bit.

## Modulation: Rate and Depth

One sine drives the 16 lines, each with its own phase. It moves the point where a line is **heard**, not the point that feeds the loop, so pitch deviations do not pile up from one echo to the next. Depth is a pitch deviation in cents. The excursion that gives it, in seconds, is

$$A = \min\left( \frac{1 - 2^{-\text{Depth}/1200}}{2\pi \cdot \text{Rate}},\ 20\ \text{ms},\ \frac{T_i}{4} \right)$$

A slow Rate or a short line may therefore give less than the requested Depth.

## Shape

Away from the centre, the input of the network is replaced by a **swell**: 128 taps per channel, at fixed pseudo-random positions, under a rising envelope. The swell lasts Decay, at most 4 s, and its envelope rises by 24 to 48 dB as the knob moves from 50 to 100.

- **Bloom** (positive): the swell feeds the network.
- **Reverse** (negative): the swell is also heard directly, and the network fades out. At −100 only the swell is heard.

## Freeze and infinite Decay

**Freeze** sets every $g_i$ to 1, removes the shelves' cuts, stops the movement and closes the input, over 50 ms. What is in the lines goes round unchanged.

At the top of the Decay range (**∞**) the loop loses nothing but still takes input. Three things then bound the level: a 5 Hz high-pass on the input, a soft clip in each line (from 0.5 up to 1.0), and a guard on the effect that leaves it intact under +3 dBFS and never lets it pass +6 dBFS. The guard also acts during Freeze, and whenever Heat or Shimmer is above 0.

## Character effects

All four are at 0 by default and then leave the signal untouched.

**Swirl** puts part of the movement into the loop. With $x$ the still read and $y$ the moving one, the line feeds back $g_i \left( x + \text{Swirl} \cdot (y - x) \right)$.

**Shimmer** adds the octave above to what enters the network, after diffusion and outside the loop, so it climbs only once. Each channel has two read heads crossing a 60 ms ring twice as fast as it is written. Before the ring, the shifted part goes through a 100 Hz high-pass and a 63-tap low-pass FIR. The latter cuts off at 0.20 times the sample rate to suppress aliasing from a quarter of the sample rate up. Its 31 samples of delay affect only the shifted part. Dry and shifted parts are blended at equal power.

**Heat** uses a one-pole low-pass at 280 Hz in each feedback line. Its output $b$ and the residual $x-b$ sum to the original signal before saturation. Both filter states (crossover and DC blocker) reset when Heat reaches zero, including during Freeze. Heat blends each line with a saturated copy of itself, then gives back a share of what Decay takes from that line on each pass:

$$s = \text{HighPass}_{5\,\text{Hz}}\left( \frac{\tanh(140\,b)}{140} + \frac{\tanh(8\,(x-b))}{8} \right), \qquad x \leftarrow \left( x + \sqrt{\text{Heat}} \cdot (s - x) \right) \cdot \min\left( g_i^{-k},\ 3.98 \right)$$

The 5 Hz high-pass in Heat is normalized to unity at Nyquist so that repeated passes through short lines cannot add gain.

The share $k$ rises from 0 to 0.8 at 90 % of the knob, then to 1.3 at 100 %. Above 1, near 94 %, the tail can sustain itself unless the 12 dB cap prevents it. With an infinite Decay there is nothing to give back, so the line gains $1 + 0.35 \cdot \text{Heat}$ to make up for what the saturator takes.

**Sweep** is a resonant band-pass on the effect. With $\varphi$ turning at the sweep rate,

$$f = 700 \cdot 2^{\,2.3 \sin \varphi}\ \text{Hz}, \qquad Q = 0.7 \cdot \left( \frac{27}{0.7} \right)^{\text{Resonance}}$$

## Ducking

The effect, and if asked the dry signal, step back while a control signal plays: the input of the track, or the side-chain bus ([ADR 0019](adr/0019-ducking.md)). The detector holds the louder of the two channels' peaks for 7 to 14 ms. With level $L$ and threshold $T$ (both as amplitudes), the reduction aims at

$$r = \min\left(1, \max\left(0, \frac{L - T}{T}\right)\right)$$

which is nothing at the threshold and everything 6 dB above it. $r$ rises in 10 ms and falls from 1 to 0 in Release; each gain is $-24 \cdot a \cdot r$ dB, where $a$ is Duck for the effect and Duck dry for the dry signal, smoothed with a 1.5 ms time constant. It comes after the ceiling and before Mix, so the loop does not know about it. Bypass cancels both. Source: `engine/Ducker.h`.

## Tempo sync

A synced Pre-delay or Size takes the duration of a note value at the host tempo, halved until it is 2 s or less. A synced Size under 10 ms is doubled. Without a host tempo, 120 BPM applies.

## Sleep

When the input, everything written into the lines and the effect have stayed under −140 dBFS for 8.5 s, longer than any memory holds, the effect is skipped. The dry signal goes on. The memories are kept, and the phases of the modulation, Sweep and Shimmer keep turning. A signal, a moved setting or a new tempo wakes it for the whole block. It never sleeps while frozen, or while a tail keeps ringing ([ADR 0018](adr/0018-veille.md)).

## Source map

| File | Content |
| --- | --- |
| `engine/Engine.cpp` | The chain around the network, parameters, sleep |
| `engine/Network.cpp` | Delay lines, gains, loop, swell mix |
| `engine/FdnMatrix.h` | Feedback matrix |
| `engine/Diffuser.h`, `Swell.h` | Input diffusion, Shape |
| `engine/Modulation.h`, `Shimmer.h`, `Sweep.h` | Movement, octave up, band-pass |
| `engine/Shelf.h`, `Cut.h`, `Ceiling.h` | Filters and level bounds |
| `engine/ParamTable.cpp`, `ParamTable.h` | Parameter ids, ranges and display texts |
