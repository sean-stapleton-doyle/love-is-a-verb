# Algorithmic reverb with era colour and a granular side: research notes

Dec 20, 2026

## Scope and goals

Love Is A Verb is a reverb plugin with three parts:

- A set of reverb modes in the spirit of Valhalla VintageVerb: halls, plates, rooms, chambers, random and chaotic spaces, and a nonlinear mode.
- Colour modes that imitate the converters, memory and arithmetic of 1970s and 1980s digital reverbs.
- A granular side that scatters grains of the input into, or alongside, the reverb.

This document collects what the reading says about each part, with the numbers needed to build it. It is not a clone of any product. Where it names hardware, it uses only facts stated in the sources listed at the end.

The tape echo and spring reverb in [Space_Echo_Design_Research.md](Space_Echo_Design_Research.md) are separate work. The section [How the Space Echo work fits](#how-the-space-echo-work-fits) says where they connect.

Quotations are limited to one short phrase per source; everything else is paraphrased. Values marked "derived" were computed for this document from a source's formula. The section [What is unverified](#what-is-unverified) lists what the reading did not settle.

## What a reverb has to get right

The sources agree on a short list of targets. Every topology below is an attempt to meet them cheaply.

| Target | Value | Source |
| --- | --- | --- |
| Echo density in the late tail | about 1000 echoes/s; listeners can't tell higher | Schroeder 1962 |
| Modal (eigentone) density | about 3 eigentones/Hz for a colourless tail | Schroeder, cited by Dattorro 1997 |
| Frequency response | peaks dense enough to be inaudible; a real room at T60 = 1 s has about 15 peaks per 100 Hz | Schroeder 1962 |
| Decay shape | close to exponential, with high frequencies decaying faster | Moorer 1979 |
| Early part | first 10 to 20 dB of decay is what listeners hear during music; the full tail only in pauses | Moorer 1979 |
| Spatial spread | outputs mutually incoherent; reverb spread across the stereo image | Gerzon 1971; Stautner and Puckette 1982 |

Two facts link these targets to memory:

- The number of modes per hertz of a recirculating network equals its total delay in seconds (derived: pole spacing cannot fall below 1/(total delay), per Stautner and Puckette). Three modes per hertz needs about 3 s of delay memory, which is the figure Blesser gives in his letter quoted by Dattorro.
- Real rooms have a modal density that grows with the square of frequency. Electronic networks have a constant one. Blesser and Smith both note this mismatch; modulation is the usual way to hide it.

### Perceptual timing

- Reflections more than 30 to 50 ms apart are heard as separate echoes. Between 1 and 30 ms they change the timbre. Below 1 ms they affect only localisation (Moorer 1979).
- Griesinger's model, summarised in Blesser and Salter (ch. 6): early reflections fuse with the direct sound and widen the source. They also mask the reverberation for about 100 ms. Envelopment is heard in a window from about 100 to 300 ms after each note, before the next note masks it.
- Gardner and Griesinger (1994, via Blesser and Salter) found that different decay curves sound equally reverberant when their energy around 200 ms matches. Griesinger (1995) proposed the slope over the first 350 ms as a better measure than T60.
- The IRCAM perceptual parameters (Jot, via DAFX §6.5.1) split the response into source presence, brilliance and warmth; room envelopment, presence and running reverberance; and late reverberance, heaviness (low-frequency decay) and liveness (high-frequency decay).

A design consequence: the energy in the 100 to 300 ms window behaves like the "amount of reverb" control, and decay time behaves like a separate control heard mainly in gaps.

## Classic topologies

Each subsection gives the structure, the published numbers and the faults the next design fixed.

### Schroeder: combs and allpasses (1961–1962)

Structure: four parallel feedback combs into two series allpasses ([Schroeder 1962](#references), fig. 6).

- A feedback comb with loop delay τ and gain g has T60 = 3τ / log10(1/|g|), so g = 10^(−3τ/T60). Its peak-to-trough ratio is (1+g)/(1−g): 15 dB at g = 0.7 and 25.6 dB at g = 0.9 (Gerzon 1972 gives the second figure).
- The allpass (credited to Logan) mixes −g of the input with (1−g²) of the comb output: H(z) = (z^−m − g)/(1 − g z^−m), with |H| = 1.
- Comb delays 30 to 45 ms, spread over a ratio of about 1:1.5, mutually incommensurate. Comb gain at most about 0.85.
- Allpasses at 5 ms and 1.7 ms with g = 0.7 raise 100 echoes/s from the combs to about 1000/s.
- A one-pole RC lowpass in each comb loop gives a longer low-frequency decay.

Faults found later:

- Series allpasses build density slowly; the reverb lags by hundreds of milliseconds. Moving one delay by two samples can turn a smooth result ragged (Moorer 1979).
- Allpass chains measure flat but sound coloured: frequency regions bunch in time, and an allpass inside a loop makes loop time, and so T60, vary with frequency (Blesser, letter quoted in Dattorro 1997).
- Long decays ring metallically.

### Moorer: lowpass combs, early reflections and noise (1979)

Structure ([Moorer 1979](#references), fig. 12): a tapped delay line for the early reflections feeds six parallel combs, each with a one-pole lowpass in its loop, followed by one allpass. A delay aligns the first late echo with the end of the early taps.

- Lowpass comb: the loop holds a one-pole lowpass with coefficient g1, and the loop gain is g2 = g(1 − g1). It is stable for 0 < g < 1. The lowpass models air absorption, smears each echo and makes the result less sensitive to the exact delays.
- Comb delays: 50, 56, 61, 68, 72 and 78 ms. Filter coefficients g1 = 0.24, 0.26, 0.28, 0.29, 0.30 and 0.32 at 25 kHz; 0.46 to 0.55 at 50 kHz.
- T60 ≈ 0.366/(1 − g) seconds, within about 10%. A comb gain near 0.83 gives about 2 s.
- Allpass: 6 ms, g = 0.7. Shorter gives a "puff-puff" around clicks; longer gives audible repetition. More combs or allpasses gave no audible gain.
- Fewer than six combs: one comb's pitch dominates; lower that comb's gain.
- Delays shorter than about 10 to 15 ms sound like the inside of a garbage can.

Early reflections, all gains positive (Moorer table 3 and the 19-tap Boston Symphony Hall set):

| Set | Tap times (s) | Gains |
| --- | --- | --- |
| 7 taps | 0, .0199, .0354, .0389, .0414, .0699, .0796 | 1.00, 1.02, .818, .635, .719, .267, .242 |
| 19 taps | 0, .0043, .0215, .0225, .0268, .0270, .0298, .0458, .0485, .0572, .0587, .0595, .0612, .0707, .0708, .0726, .0741, .0753, .0797 | 1.0, .841, .504, .491, .379, .380, .346, .289, .272, .192, .193, .217, .181, .180, .181, .176, .142, .167, .134 |

Moorer's main finding: the best halls' impulse responses sound like Gaussian noise under an exponential envelope. A synthetic response made that way, with a direct impulse about 12 times the noise level, sounded more natural than any recursive design he tried. Filtering the noise sets frequency-dependent decay; two independent noises give fully uncorrelated stereo. DAFX §6.5.1 repeats the claim. This is the root of noise-convolution reverbs and of grain clouds used as impulse responses.

Geometric simulation (image sources) did not sound like real rooms: diffusion from irregular surfaces washes out all but the first few images.

### Gerzon: orthogonal matrix feedback and unitary networks (1971–1972)

Michael Gerzon described the feedback delay network in [Studio Sound](#references) a decade before Stautner and Puckette.

Part One (December 1971):

- Each of N delay lines feeds an N×N orthogonal (energy-preserving) matrix, whose outputs return to the lines through a common gain g. Total loop gain below 1 gives a clean exponential decay.
- Two lines with a 2×2 rotation by angle θ:
  - θ = 0: two separate mono reverbs.
  - θ ≈ 1–2°: two rooms connected by a doorway.
  - θ ≈ 10–80°: reverb spreads evenly across the stereo image; about 45° spreads fastest.
  - θ below about 20°: energy stays near the input channel first and then spreads, which imitates early reflections near the source.
- Three or four incommensurable lines suffice for good four-channel reverb.
- Two strongly coupled pairs, weakly coupled to each other, model two parts of a building.
- With tape delay lines, wow and flutter cancels the treble of cross-delays in a simple loop. In an orthogonal unit it smears the treble's position instead.

Part Two (January 1972):

- A unitary circuit is the N-channel analogue of an allpass. N unit-gain delays are unitary; an orthogonal matrix is unitary; cascades are unitary.
- **Feedback modification**: wrap any unitary circuit U in a loop with gain g, output −g·input + (1−g²)·loop. The result is unitary. With U = delays plus a matrix, this is a colourless stereo reverb that includes the dry path.
- **Fig. 5, the two-stage design**: a feedback modification with gain h around a cascade of two colourless units with gains f and g. The first unit uses short delays (about 20 ms average) and a variable matrix V; the second uses long delays (about 100 ms) and a matrix X.
  - Direct gain = (fg − h)/(1 − fgh). With h = fg the output is all reverb. With f = g = 0.71, moving h from 0.5 to −0.5 takes the wet share from 100% to 36% without much change in T60.
  - T60 changes with fg held constant: with fg = 0.5, moving g from 0.625 to 0.8 takes T60 from about 1.5 s to just over 3 s.
  - Varying matrix V changes how fast early echoes spread from their starting positions, which Gerzon offers as a way to imitate different rooms.
  - Minimum useful size: two channels, four incommensurable delays.
- Bass decay: replace the loop gain on the longest delays with a step filter (for example 0.7 at mid frequencies, 0.8 in the bass). A first-order allpass-like step filter keeps the network unitary if the (1−g²) path is phase-compensated; otherwise use a minimum-phase step and accept slight colour.
- Noise: feedback raises delay-line noise by 1/(1−g²) in power, 2.9 dB at g = 0.7 and 7.2 dB at g = 0.9. In a digital unit, internal words must be longer than the converter's, because the loop recirculates quantisation noise.

### Stautner and Puckette: the feedback delay network (1982)

Structure ([Stautner and Puckette 1982](#references)): Y = D(X + G·Y), with D a diagonal of delays and G a feedback matrix.

- Stability: the network is stable if ‖G·X‖ < k‖X‖ with k < 1 for every X. The easy case is G = diag(k_i)·U with U unitary. Products of 2×2 rotations build larger unitaries.
- Four channels (speakers at the corners of a square): G = g/√2 · [[0,1,1,0], [−1,0,0,−1], [1,0,0,−1], [0,1,−1,0]], |g| < 1. One multiply per channel.
- Delays 66.3, 75.3, 88.2 and 97.1 ms, each jittered by random interpolated noise of 1.0, 1.1, 1.7 and 0.6 ms at 3.1, 3.5, 1.11 and 3.973 Hz. A 9 kHz lowpass in each loop.
- Delay lengths near the room's mean free path give a sense of its size; shorter delays sound more coloured.
- Early reflections come from an image-source model and are tapped into the delay lines by quadrant of arrival.
- Known fault: long decays on pure-tone bursts fluctuate as a few excited modes beat. The limit is the mode spacing of 1/(total delay). Random modulation of the delays hides it.

### Jot: equal decay for every mode (1991–1992)

Summarised in [DAFX §6.5.3](#references) (Jot's papers were not read):

- Write the network as s_i(n + m_i) = Σ_j a_ij s_j(n) + b_i x(n). With a unitary A it is lossless.
- Attenuate each delay by g_i = α^m_i. All poles then shrink by the same factor and every mode decays at the same rate: T_d = −3T_s / log10 α.
- For frequency-dependent decay, use a filter per delay, G_i(z) = A(z)^m_i, so that neighbouring modes still decay at the same rate and no single mode rings on.
- Circulant matrices have eigenvalues equal to the DFT of their first row; their angles set the diffusion. The limits are a diagonal matrix (mirror walls) and rows of equal-magnitude random-sign entries (maximum diffusion).
- Rocchesso's Ball-within-the-Box model derives delay lengths from a room's geometry: each harmonic series of normal modes is one plane-wave loop, equivalent to one comb of length 1/f0.

### Griesinger and Dattorro: the plate-class tank (1997)

[Dattorro 1997](#references) published a network "in the style of Griesinger" (fig. 1). Sample rate 29761 Hz; delays in samples at that rate (multiply by 1.6128 for 48 kHz, derived):

1. Predelay, then a one-pole lowpass (bandwidth 0.9995).
2. Four input allpasses: 142 and 107 (coefficient 0.75), then 379 and 277 (0.625).
3. A tank of two halves in a figure eight, each fed from the other's end:
   - Left: input + right end → modulated allpass 672 + excursion (coefficient −0.70) → delay 4453 → damping lowpass (0.0005) → ×decay → allpass 1800 (0.50) → delay 3720 → ×decay → right half.
   - Right: input + left end → modulated allpass 908 + excursion (−0.70) → delay 4217 → damping → ×decay → allpass 2656 (0.50) → delay 3163 → ×decay → left half.
4. Defaults: decay 0.50; second decay diffusion = decay + 0.15, clamped to 0.25–0.50; excursion up to 16 samples, about 8 in practice, at about 1 Hz with the two allpasses in quadrature.
5. Output taps, each ×0.6 (n24_30 is delay 4453, n31_33 allpass 1800, n33_39 delay 3720, n48_54 delay 4217, n55_59 allpass 2656, n59_63 delay 3163):
   - Left = +n48_54[266] +n48_54[2974] −n55_59[1913] +n59_63[1996] −n24_30[1990] −n31_33[187] −n33_39[1066]
   - Right = +n24_30[353] +n24_30[3627] −n31_33[1228] +n33_39[2673] −n48_54[2111] −n55_59[335] −n59_63[121]

What Dattorro says about it:

- It is the smallest network his group found that met their listening requirements, and it was tuned by ear.
- The most sought-after commercial reverbs are coloured. Engineers often want instant high density, a smooth exponential decay and randomised phase, which defines the plate class.
- The network uses about 22K words at 29.8 kHz, far below Schroeder's eigentone criterion, so density of echoes and decorrelation can stand in for modal density.
- Modulation has no physical analogue. It breaks up the "picket fence" of resonances, is essential on drums and can sound like vibrato on piano. Ideally every tank delay is modulated at a different rate and depth. Linear interpolation adds a time-varying lowpass; allpass interpolation avoids it. The LFO must update at audio rate.
- Rooms can be emulated convincingly at 20 to 24 kHz because air absorbs the high frequencies quickly and the wet signal is mixed with the dry.

### Smith: waveguide networks (1985)

[Smith STAN-M-39](#references) builds a reverb from bidirectional delay lines meeting at lossless scattering junctions:

- Junction pressure P_J = 2 Σ Γ_i P_i⁺ / Σ Γ_i; outgoing waves P_i⁻ = P_J − P_i⁺. With equal impedances and a power-of-two branch count, a junction needs no multiplies.
- The lossless prototype has infinite decay. Losses (or lowpasses bounded by 1) set T60 separately from the structure, so a freeze mode is natural. Branch loss g_i ≈ 0.001^(D_i/T60).
- Junctions can vary in time without changing stored energy. Random variation moves the output towards exponentially decaying white noise. Slow sinusoidal or FM variation gives an "undulating" reverb; keep it below audio rate or it adds AM sidebands. Random switching needs about 100 ms crossfades.
- Moving walls: slide a junction along two waveguides so the delay one loses the other gains; total energy stays constant.
- Taking outputs at junctions colours the sound less. Branch delays on a Fibonacci series worked well.
- Diffuseness test: the steady-state response to a sine, read across all delay memory, should have Rayleigh-distributed amplitude.

### Convolution

- Direct FIR convolution is exact but costly. Block FFT convolution has a latency of two blocks. Gardner's partitioned method uses chunks that double in size and removes the latency (DAFX §6.5.4; Roads ch. 5).
- Recursive networks remain preferable when the room must change while the music plays (DAFX §6.5.4).

## What the 1970s and 1980s hardware did

Only facts stated in the reading are listed here.

| Device | Year | What the sources say |
| --- | --- | --- |
| NBC reverb chambers | 1932 | about 50 m³ each; too small, regular and resonant (Blesser and Salter ch. 3) |
| Hammond spring reverb | 1939 | spring delay line inside a home organ, after Wegel at Bell Labs (Blesser and Salter ch. 3) |
| Tape echoes (Binson Echorec, Swissecho, Selmer, Watkins Copycat) | 1950s–60s | multi-head tape loops, paired with springs by guitarists (Blesser and Salter ch. 3) |
| EMT 140 steel plate | about 1958–1960 | needed a forklift to move (Blesser and Salter ch. 3) |
| AKG spring with random etching | about 1970 | Fidi 1970 (Blesser and Salter ch. 3) |
| EMT 240 gold foil plate | about 1970 | Kuhl 1970 (Blesser and Salter ch. 3) |
| Grampian spring | before 1971 | two springs, 29 and 37 ms (Gerzon 1971) |
| EMT 250 | 1977 | first all-digital studio reverb (Bäder and Blesser); 32 kHz, 8K words; eigentone density emulated by randomising delay lines (Dattorro 1997, Blesser and Salter) |
| Lexicon 224 | 1979 | 20 kHz, 16K words, memory doubled soon after (Dattorro 1997) |
| Commercial "stereo" unit | about 1971 | two mono reverbs in one box, which Gerzon criticises (Gerzon 1972) |

Memory per device (derived): 8K words at 32 kHz is 0.26 s; 16K words at 20 kHz is 0.82 s; Dattorro's tank is about 0.74 s. All are far below the 3 s that Schroeder's eigentone criterion asks for. Blesser recalls early boxes with about 150 ms of memory that excited so few modes that the tail beat at about 6 Hz. This is why randomised or modulated delays were essential in that era, and part of why those units sound the way they do.

Other era traits named in the reading:

- **Bandwidth.** A 20 kHz rate caps the wet signal below 10 kHz; 32 kHz below 16 kHz (derived, before anti-alias filter roll-off). Dattorro argues this costs little for rooms.
- **Fixed-point noise.** Recursive filters amplify quantisation error by about 1/(1−g) (Moorer: 12 good output bits need 14 to 16 internal bits). Lattice allpasses limit-cycle at zero input, which Dattorro describes as a "whooshing ocean" noise floor. Magnitude truncation removes it at a cost of 0 to 6 dB in THD+N.
- **Loop noise gain.** Converter and delay-line noise rises by 1/(1−g²) in a feedback loop (Gerzon 1972).
- **Analogue loop gains.** Before digital delay lines, loop gains above about 0.7 were hard to keep stable and accurate (Gerzon 1972).

## Era colour as parameters

The reading supports building colour modes from a few independent controls rather than from fixed presets. A proposal, for discussion:

| Control | Range | What it imitates |
| --- | --- | --- |
| Internal sample rate | 20, 29.76, 32 kHz or host rate | converter rate and wet bandwidth; run the tank at that rate with band-limited resampling at the edges |
| Anti-alias lowpass | steep, at 0.4 to 0.45 of the internal rate | the converter filters |
| Word length | 12 to 24 bits, inside the loop | recirculating quantisation noise |
| Rounding | round, truncate, magnitude-truncate | the noise floor's character, including limit cycles |
| Memory budget | cap on total tank delay | mode density and the beating of small boxes |
| Modulation | none, randomised delays, quadrature LFO | the EMT 250's randomisation, Griesinger-style chorusing |
| Converter noise | level and spectrum | input and output noise, raised by loop gain |

Each VintageVerb-style colour mode would then be a set of values for these controls. The values for any specific product are not in the reading; see [What is unverified](#what-is-unverified).

## A possible mapping from modes to topologies

This mapping is a proposal from the reading, not a statement about how Valhalla builds its modes.

| Mode family | Topology | Why |
| --- | --- | --- |
| Plate, Smooth Plate, Dirty Plate | Dattorro/Griesinger tank | instant high density and smooth decay are the plate class by Dattorro's definition |
| Concert Hall, Bright Hall, Cathedral, Palace, Sanctuary | FDN of 8 to 16 delays with Jot attenuation and early-reflection taps | separate T60 per band, long tails, controllable spread |
| Hall with era colour | Gerzon two-stage network (short delays and a variable matrix, then long delays) | early spread and dry/wet are separate controls inside one colourless network |
| Room, Smooth Room, Ambience, Chamber | short FDN or Moorer lowpass combs behind a strong early-reflection FIR | the early part carries the character of small spaces |
| Random Space, Smooth Random, Chaotic modes | delays or junctions varied randomly in time (EMT 250 practice; Smith; Stautner and Puckette) | randomisation hides low mode density and changes the tail continuously |
| Chorus Space | deep, slow sinusoidal delay modulation | Smith's "undulating" reverb; Dattorro's vibrato warning sets the limit |
| Nonlin | noise or grain cloud under a non-exponential envelope (Moorer; Roads) | Roads: a linear or logarithmic cloud envelope sustains unnaturally, a rising one builds up like no real space |

Blesser and Salter (ch. 5) give the wider licence: attack, sustain, decay shape, density build-up and resonance density can each have their own control, and the spectrum can even widen during the decay.

## Granular options

### What the grain parameters do

From [Roads, Microsound](#references) ch. 3 and 5:

| Parameter | Effect |
| --- | --- |
| Grain duration | below 2 ms a click; pitch vague at 5 ms and clear by 25 ms; 10 ms fluttering; 50 ms stable pitch; 100 to 200 ms aperiodic tremolo. Below about 40 ms a sampled source loses its identity. |
| Envelope | Gaussian is smoothest (sidelobes −42 dB); Tukey is louder and brighter (−18 dB); expodec (sharp attack, exponential decay) smears least in convolution; rexpodec sounds reversed; Gaussian grains add a "churning" when convolved |
| Density | for 25 ms grains: under 15/s rhythmic; 15 to 25/s fluttering; 25 to 50/s grain order disappears; 50 to 100/s a texture band; above 100/s a continuous mass that can resemble reverberation |
| Fill factor | density × duration. Under 0.5 sparse; about 1 covered; over 1 packed. A solid asynchronous cloud needs density of at least 2/duration |
| Spectrum | a grain's envelope modulates its content; sidebands sit at 1/duration. Randomising onset times blurs the resulting formant |
| Spatial | a separate position per grain gives a three-dimensional cloud even in stereo; random dispersion works best for long grains at low density |
| Duration shorter than one waveform period | unipolar output with a DC offset; needs a DC blocker |

### Ways to join grains to the reverb

Each option is drawn from Roads ch. 5 unless marked.

1. **Granular pre-diffuser.** A real-time granulator is a delay line with moving read heads (Truax). Its heads, with jittered position, pitch and pan, feed the reverb input. Density and duration set how smeared the input is before the tank. Real-time granulation cannot read the future, so it can stretch time but not shrink it.
2. **Grain cloud as an impulse response.** Convolving with a cloud of grains gives a "quasi-reverberation". A sparse cloud gives scattered echoes; a dense one fuses into an uneven tail. The grains' pitch and spectrum set its colour. Expodec grains with an exponentially decaying cloud envelope give the closest thing to reverb. Synchronous clouds below 10 grains/s give metrical echoes "resembling tape echo". Roads's fig. 5.6 used 1000 grains of 9 ms, centred at 14 kHz with 5 kHz bandwidth, mixed 5:1 with the dry speech. This joins Moorer's noise-IR result to granular synthesis.
3. **Per-grain send.** Each grain gets its own dry/wet ratio, or is sent at random to one of several reverbs (short or long, dark or bright). It is striking at low density and fuses into ordinary reverb at high density.
4. **Freeze and reverse.** Loop the read heads over a held buffer to freeze. Rexpodec grains, or a rising noise envelope, give a reversed swell. A lossless network (Smith) freezes the tank itself.
5. **Selective granulation.** Split the input by band or by level, granulate one part and mix it back with the rest.
6. **Inside the loop.** Granulating inside the tank's feedback path is not covered by the reading. It would change the decay, because grain envelopes remove energy. Treat it as an experiment.

Implementation scale: Truax's 1986 system ran 20 streams of 100 grains/s from a 170 ms buffer on a 4K-word processor. A modern CPU can run hundreds of grains per block.

## How the Space Echo work fits

- Gerzon (1971) discusses tape-delay reverbs directly: wow and flutter cancels the treble in a simple loop and smears it in an orthogonal one. A tape-coloured mode could put the Space Echo delay model inside a small orthogonal network.
- The spring model in the Space Echo document could become a Spring mode beside the plate and hall modes. For now it is built inside the tape echo mode, two springs in parallel with the echo: see [tape-echo.md](tape-echo.md).
- Roads's metrical grain echoes and the tape echo cover similar ground. One shared delay and modulation core could serve both.

## Calibration and test plan

Checks to run on each mode, with the source for each method:

1. **Decay.** Energy decay curve by Schroeder backward integration, EDC(t) = ∫ₜ^∞ h². Report RT30 (line fit −5 to −35 dB) and EDT (0 to −10 dB) per octave (Li and Cox §8.8.1). Compare with the set T60.
2. **Double slope.** Fit e[n] = α·a₁ⁿ + (1−α)·a₂ⁿ to the envelope to catch non-exponential decay (Li and Cox §8.9). Use it to confirm the Nonlin and coupled-room modes as well as to find faults.
3. **Echo density.** Count reflections per second over time. A diffuse room's reflection density grows as 4πc³t²/V (Li and Cox §8.8.1); the late tail needs about 1000/s.
4. **Diffuseness.** Feed a steady sine and check that amplitudes across the delay memory are Rayleigh-distributed (Smith).
5. **Ringing modes.** Long tone bursts at several frequencies; look for beating in the tail (Stautner and Puckette).
6. **Window energy.** Energy between 100 and 300 ms relative to the direct sound, as a check on how loud the reverb will sound (Griesinger, via Blesser and Salter).
7. **Noise floor.** Impulse, then silence: measure the floor and look for limit cycles in each rounding mode (Dattorro; Moorer).
8. **Modulation.** Measure pitch deviation on a sustained sine; keep it below the point where piano sounds detuned (Dattorro).
9. **Stability.** For every matrix, check that it is orthogonal to rounding error; for every loop filter, check that its gain stays below 1 at all frequencies (Moorer: g < 1/max|T|).

## What is unverified

### How the sources were read

- Schroeder 1962, Stautner and Puckette 1982, Moorer 1979, Smith's 1985 paper in STAN-M-39, both Gerzon articles, DAFX §6.5 and Microsound ch. 3 were read in full. The rest of STAN-M-39 was skimmed.
- Dattorro 1997: the reverb section in full, the filter sections skimmed. Part 2 (interpolation, chorus, noise) is not in the folder.
- Moorer 1979, STAN-M-39 and Studio Sound January 1972 are scans read through OCR. Moorer's tables were checked against the page images. Gerzon's fig. 4 and fig. 5 and the text beside them (pages 24 to 26) were later read from the page images: they confirm the feedback modification (output −g·input + (1−g²)·loop), fig. 5's three boxes, the 20 ms and 100 ms averages, and "the simplest stereo version... a two channel unit incorporating four incommensurable delay lines". See [gerzon.md](gerzon.md).
- Blesser and Salter was skimmed for its chapters on artificial reverb and spaciousness. Li and Cox was read only in §8.8.1 and §8.9.

### Items to confirm

- [ ] What VintageVerb's colour modes change, and which hardware each mode imitates. valhalladsp.com refused automated reading, and no Valhalla text was read. Earlier guesses in this project (Hall1984 after the Lexicon 224 family; Nonlin after the AMS RMX16) came from search summaries.
- [ ] The AMS RMX16 and its nonlinear programs: nothing in the reading covers it.
- [ ] Word lengths and arithmetic of the EMT 250 and Lexicon 224.
- [ ] Jot and Chaigne 1991 and Jot 1992, known here only through DAFX.
- [ ] Gerzon's ratio range for two delay lines in one loop (Part One); the OCR is unclear between 2/3 and 3/4.
- [ ] Griesinger's own papers (1991, 1995, 1999), known here only through Blesser and Salter and DAFX.

### Derived here, not stated in a source

The mode density from total delay, the memory per device in seconds, the wet bandwidth per sample rate, the 48 kHz scale factor for Dattorro's delays and the noise-gain formula behind Gerzon's 2.9 and 7.2 dB figures.

Found while building Gerzon's fig. 5 ([gerzon.md](gerzon.md), "Decay"): with an all-reverb outer loop the decay has two slopes. The early one is fixed by the structure; below all-reverb the late one has a floor of about 3 × (average loop) / −log₁₀ D, where D is the network's direct gain. The normalised feedback modification, which stays unitary with a different gain per channel, is also derived here.

## References

| Source | Used for | Read |
| --- | --- | --- |
| Schroeder 1962, Natural Sounding Artificial Reverberation, J. Audio Eng. Soc. 10(3), 219–223 | combs, allpasses, density targets | full text |
| Schroeder and Logan 1961, "Colorless" artificial reverberation, IRE Trans. Audio ([10.1109/tau.1961.1166351](https://doi.org/10.1109/tau.1961.1166351)) | allpass origin | not read; cited by Schroeder and Gerzon |
| Gerzon 1971, Synthetic Stereo Reverberation, Part One, Studio Sound, December 1971, 632–635 | orthogonal matrix feedback | full text |
| Gerzon 1972, Synthetic Stereo Reverberation, Part Two, Studio Sound, January 1972, 24–28 | unitary networks, two-stage design, noise | full text (OCR) |
| [Moorer 1979, About This Reverberation Business, Computer Music Journal 3(2), 13–28](https://doi.org/10.2307/3680280) | lowpass combs, early reflections, noise IR | full text (OCR) |
| [Stautner and Puckette 1982, Designing Multi-Channel Reverberators, Computer Music Journal 6(1), 52–65](https://doi.org/10.2307/3680358) | FDN, modulation | full text |
| [Smith 1987, Music Applications of Digital Waveguides, CCRMA STAN-M-39](https://ccrma.stanford.edu/files/papers/stanm39.pdf) | waveguide networks | reverb paper in full (OCR), rest skimmed |
| [Dattorro 1997, Effect Design Part 1: Reverberator and Other Filters, J. Audio Eng. Soc. 45(9), 660–684](https://ccrma.stanford.edu/~dattorro/EffectDesignPart1.pdf) | plate tank, hardware facts, modulation, limit cycles | reverb section in full |
| Zölzer (ed.) 2002, DAFX: Digital Audio Effects, Wiley, ch. 6 (Rocchesso) | Jot attenuation, perceptual parameters, convolution | §6.5 in full |
| [Roads 2001, Microsound, MIT Press](https://doi.org/10.7551/mitpress/4601.001.0001) | grain parameters, granulation, grain-cloud convolution | ch. 3 and relevant parts of ch. 5 |
| [Blesser and Salter 2007, Spaces Speak, Are You Listening?, MIT Press](https://doi.org/10.7551/mitpress/6384.001.0001) | hardware history, Griesinger window | skimmed |
| [Li and Cox 2019, Digital Signal Processing in Audio and Acoustical Engineering, CRC Press](https://doi.org/10.1201/9781315117881) | decay measurement | §8.8.1 and §8.9 |

DOIs were resolved against Crossref on the date above. The AES and Studio Sound items have no DOI; the PDFs are in this folder and ignored by git.
