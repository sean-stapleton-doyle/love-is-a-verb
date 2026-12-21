# Space Echo tape delay and spring reverb: DSP design document

Dec 20, 2026 · @Seán

> **Built.** The first version is the plugin's fifth mode, "Tape echo": see [tape-echo.md](tape-echo.md). It settled these of the "Items to confirm" by choice, not from a source: the speed range (head 1 from 69 to 177 ms), the motor time constants (0.5 s up, 0.9 s down), the tone controls inside the loop, the springs fed from the preamp in parallel with the echo, two springs with a 2 s decay, and the tape curve set to 3% third harmonic at full scale. They stay open as questions about the hardware.

## Scope and goals

The target is a plugin that behaves like a three-head tape echo with a spring reverb, assembled from published models and tuned by ear. It is not a component-level clone of the Roland RE-201.

In scope:

- A delay whose time is set by tape velocity, with three playback taps and the pitch behaviour that follows from changing speed.
- Wow and flutter as a velocity disturbance with periodic and random parts.
- Tape saturation and speed-dependent playback losses, both inside the feedback loop.
- Stable, controllable self-oscillation.
- A parametric spring reverb in parallel with the echo.
- Input drive and bass and treble controls on the echo path.

Out of scope for the first version: circuit simulation of the preamp, tape splices and dropouts, hiss, and neural models. Each can be added later without changing the architecture.

Three rules shape the design:

1. Tape velocity is the only state that sets delay time. Delay, pitch shift and loss bandwidth are all derived from it.
2. Every nonlinear and lossy element sits inside the loop, so each repeat is degraded once more.
3. Parameters are in physical units (m/s, metres, A/m) where a published value exists, so literature values can be dropped in.

Quotations are limited to one short phrase per source; everything else is paraphrased and linked. Sources marked “(not read in full)” were seen only as an abstract or a secondary summary. The last two sections list what is unverified.

## The RE-201 as a system

The RE-201 is a free-running tape loop with one record head, three fixed playback heads and a spring reverb, and its delay time is set by motor speed alone. A CCRMA seminar abstract by Jonathan Abel puts it this way: the delay is “controlled by varying tape speed across fixed record and playback heads” ([CCRMA 2010](https://chrischafe.stanford.edu/events/dynamic-motion-of-corrugated-ribbon-in-ribbon-microphone-echoplex-and-spaceecho-models)). The DAFX book chapter adds that “The Space Echo provides up to three separate delays which are summed” ([Välimäki et al. 2011](https://doi.org/10.1002/9781119991298.ch12)) (not read in full).

### Published figures

| Quantity | Value | Source |
| --- | --- | --- |
| Tape speed | about 12 to 40 cm/s | [Roland service notes, 1978](https://archive.org/stream/Roland_RE-101_RE-201_Service_Manual/Roland_RE-101__RE-201_Service_Manual_djvu.txt) |
| Bias voltage | 50 to 60 Vrms across the erase head | Roland service notes |
| Tone controls | treble +10 dB at 5 kHz, bass +10 dB at 100 Hz | Roland service notes |
| Signal-to-noise | 60 dB, A-weighted | Roland service notes |
| Instrument input | -24 dBm (44 mV), 16 kΩ | Roland service notes |
| Output for that input | -15 dBm in echo mode | Roland service notes |
| Head 1 delay | 69 to 177 ms | [UAD RE-201 plugin manual](https://help.uaudio.com/hc/en-us/articles/33538271334164-Roland-RE-201-Space-Echo-Manual) |
| Head 2 delay | 131 to 337 ms | UAD plugin manual |
| Head 3 delay | 189 to 489 ms | UAD plugin manual |
| Speed-change settling | roughly 1 s when speeding up, 2 s when slowing down | [Downing and Terjesen 2016](https://hajim.rochester.edu/ece/sites/zduan/teaching/ece472/projects/2016/Downing_Terjesen_paper.pdf), a student project report |

The delay ranges are those of a licensed plugin, not a hardware specification. The service notes were read from OCR text, and the bias frequency is not in the part that was legible.

### Head geometry inferred from the delay ranges

Delay is head distance over tape speed, so the ratio of the three delays gives the ratio of the head distances from the record head.

```latex
\tau_k = \frac{d_k}{v}, \qquad d_1 : d_2 : d_3 \approx 1 : 1.90 : 2.75
```

Both ends of the plugin’s ranges give the same ratio (69:131:189 and 177:337:489). The heads are therefore not at 1:2:3 from the record head. Boss describes “three evenly-spaced reply heads” ([Boss, Space Echo Sounds](https://articles.boss.info/?p=29094)). The two agree if the playback heads are evenly spaced at about 0.9 of the record-to-first-head distance, which gives 1 : 1.90 : 2.80. Treat the ratio as provisional until a real unit is measured.

The plugin’s delay ratio (177/69 = 2.6) is also smaller than the service notes’ speed ratio (40/12 = 3.3). The two sources therefore cannot both be exact. This design stores head positions as delays at a reference speed and takes the speed range as a parameter.

### Mode selector

| Position | Heads | Reverb |
| --- | --- | --- |
| 1 | 1 | off |
| 2 | 2 | off |
| 3 | 3 | off |
| 4 | 2 + 3 | off |
| 5 | 1 | on |
| 6 | 2 | on |
| 7 | 3 | on |
| 8 | 1 + 2 | on |
| 9 | 2 + 3 | on |
| 10 | 1 + 3 | on |
| 11 | 1 + 2 + 3 | on |
| 12 | none | on |

The table follows the UAD plugin manual. The same manual says the bass and treble controls act on the echo signal only, and that Intensity sets the feedback level and can drive the loop into self-oscillation.

## Signal graph

The echo is one feedback loop around a tape delay, the reverb runs in parallel from the preamp, and tape speed is the single control input to both the delay and the loss filter.

*Diagram: Every lossy and nonlinear stage sits inside the feedback loop (plugin signal graph · echo loop, parallel reverb, transport control)*

Solid arrows carry audio and dashed arrows carry tape speed. The dry signal also feeds the output mix directly. The tone block is drawn inside the loop as the default; its true position on the hardware is one of the open items.

## Tape transport and delay core

The delay line is driven by tape position, and the delay each head sees is whatever makes the tape travelled since recording equal to that head’s distance.

### Governing relation

Let v(t) be tape velocity and d\_k the distance from the record head to playback head k. The delay τ\_k(t) is defined implicitly:

```latex
\int_{t-\tau_k(t)}^{t} v(s)\,ds = d_k
```

Differentiating with respect to t gives the rate at which the read point moves through recorded time, which is also the pitch ratio of the echo:

```latex
1 - \dot{\tau}_k(t) = \frac{v(t)}{v\big(t-\tau_k(t)\big)}
```

Playback pitch is the speed now divided by the speed when that piece of tape was recorded. At constant speed the ratio is 1 and τ\_k = d\_k / v. After a speed step the pitch shift lasts exactly one delay time per head, then vanishes. Material already circulating in the feedback loop is shifted again on every pass.

### Discrete implementation

Keep two circular buffers of equal length, written once per sample: the record signal x\[n\] and the cumulative tape position X\[n\].

```latex
X[n] = X[n-1] + \frac{v[n]}{f_s}
```

Each head keeps a fractional read index r\_k (in samples). Advance it by the velocity ratio, then correct any accumulated error with one Newton step on the position buffer:

```latex
r_k \leftarrow r_k + \frac{v[n]}{\tilde v(r_k)}, \qquad
e_k = X[n] - \tilde X(r_k) - d_k, \qquad
r_k \leftarrow r_k + \frac{e_k\, f_s}{\tilde v(r_k)}
```

Here a tilde means linear interpolation at a fractional index, and the write-time velocity is recovered from the position buffer as a first difference times f\_s. The output of head k is x interpolated at r\_k.

Implementation notes:

- Hold X in double precision and subtract a common offset whenever it exceeds a few thousand metres.
- Interpolate the signal with a 4-point Hermite or Lagrange kernel at minimum. A first-order allpass interpolator, as used in the Rochester project, is a poor fit for a read pointer whose rate changes every sample.
- When the pitch ratio exceeds 1 the read is a downsampling operation and aliases. The tape loss filter removes most of the offending band at low speeds; for large upward sweeps use a windowed-sinc kernel whose cutoff scales with 1/ratio.
- Buffer length must cover d\_3 / v\_min plus the slow-down transient. Two seconds is ample for the ranges in the previous section.
- [Zavalishin and Parker 2018](https://dafx.de/paper-archive/details/HeLd0OAtZr6hPw_63LViZg) (not read in full) describe a constant-cost alternative that stores the signal in the tape domain. It matters only if CPU load at fast speeds becomes a problem.

### Motor model

The Repeat Rate knob sets a target speed; the motor follows with a first-order lag whose time constant depends on direction.

```latex
v^{*} = v_{\min}\left(\frac{v_{\max}}{v_{\min}}\right)^{p}, \quad p \in [0,1], \qquad
\dot v = \frac{v^{*} - v}{T}, \quad
T = \begin{cases} T_{\uparrow} & v^{*} > v \\ T_{\downarrow} & v^{*} \le v \end{cases}
```

Starting values: v\_min = 0.12 m/s, v\_max = 0.40 m/s, T\_up = 0.5 s, T\_down = 0.9 s. The time constants are chosen so that 86% settling takes about 1 s and 2 s, matching the Rochester measurement. That report is ambiguous about whether its figures are time constants or settling times, so tune these by ear.

## Wow and flutter

Wow and flutter enter as a fractional disturbance on tape velocity, built from sinusoids locked to the rotating parts plus low-pass noise. The Echoplex model of Arnardottir, Abel and Smith has the same structure: it “separately generates the quasiperiodic capstan and pinch wheel components and drift” ([Arnardottir et al. 2008](https://aes2.org/publications/elibrary-page/?id=14800)) (not read in full).

### Velocity model

```latex
v(t) = \bar v(t)\,\big[1 + \varepsilon(t)\big], \qquad
\varepsilon(t) = \sum_{i}\sum_{h=1}^{H} a_{i,h}\sin\!\big(h\,\phi_i(t) + \theta_{i,h}\big) + \eta(t)
```

Each rotating part i (capstan, pinch roller) has radius r\_i and a phase that integrates the mean speed, so its frequency tracks the Repeat Rate control:

```latex
\dot\phi_i(t) = \frac{\bar v(t)}{r_i}, \qquad f_i = \frac{\bar v}{2\pi r_i}
```

The drift term η is low-pass noise. An Ornstein-Uhlenbeck process is the simplest form:

```latex
\eta[n] = \rho\,\eta[n-1] + \sigma\sqrt{1-\rho^{2}}\;w[n], \qquad \rho = e^{-1/(f_s T_\eta)}, \quad w[n]\sim\mathcal N(0,1)
```

The Rochester RE-201 measurement found the drift spectrum had a “sharp cutoff at approximately 1 Hz” ([Downing and Terjesen 2016](https://hajim.rochester.edu/ece/sites/zduan/teaching/ece472/projects/2016/Downing_Terjesen_paper.pdf)). A second-order low-pass at 1 Hz on white noise matches that better than the first-order process above. The same report measured capstan and pinch-wheel harmonics but did not publish their values.

### What the echo hears

For small ε the delay deviation is the velocity disturbance integrated over one delay time, and the pitch deviation is its difference across one delay time:

```latex
\delta\tau_k(t) \approx -\int_{t-\tau_k}^{t}\varepsilon(s)\,ds, \qquad
\frac{\delta f}{f}(t) \approx \varepsilon(t) - \varepsilon(t-\tau_k)
```

Two consequences follow. A flutter component at frequency F reaches the pitch with gain 2|sin(π F τ\_k)|, so it cancels when F τ\_k is an integer and doubles when F τ\_k is a half-integer. The three heads therefore carry different flutter from the same transport, and the audible wobble changes with Repeat Rate even at fixed depth.

This assumes the tape moves rigidly between the heads. Scrape flutter, a longitudinal vibration of the tape itself, breaks that assumption. If wanted, add a small independent band-limited noise term per head.

### Starting values

| Parameter | Start at | Basis |
| --- | --- | --- |
| Capstan radius | 2 mm | assumption |
| Pinch roller radius | 8 mm | assumption |
| Periodic depth per part | 0.05% to 0.15% of speed | assumption |
| Harmonics per part | 3, falling 6 dB each | assumption |
| Drift standard deviation | 0.05% to 0.3% of speed | assumption |
| Drift cutoff | 1 Hz | Downing and Terjesen 2016 |

None of the depths is a measured RE-201 value. For scale, [Mikkonen et al. 2023](https://doi.org/10.48550/arXiv.2305.16862) report a delay-trajectory standard deviation near 0.01% of the mean delay for a well-kept Akai reel-to-reel deck. A worn tape echo is expected to sit well above that.

### Measuring it

Three published methods recover the delay trajectory from a real machine:

- A pulse train. Mikkonen et al. use 100 pulses per second: “The measurement signal consists of a train of unit impulses spaced T=1/f apart”. [Chowdhury 2019](https://dafx2019.bcu.ac.uk/papers/DAFx2019_paper_3.pdf) used a 1000-pulse train and fitted a periodic function to the timing error.
- A steady tone. Downing and Terjesen recorded 30 s of 3.15 kHz and tracked zero-crossing periods.
- The standard meter. “Weighted peak flutter is measured using a 3150-Hz tone transmitted through the equipment” ([AES6-2008](https://aes2.org/standards-store/?id=15)) (not read in full), with a weighting that peaks near 4 Hz.

Apply the same demodulation to the plugin’s output to compare model and machine on one number.

## Tape magnetics

The record process is modelled at two levels: a static saturating curve as the default, and the Jiles-Atherton hysteresis equation as a high-quality option. Both sit between a record pre-emphasis filter and the delay line write.

### Level 1: static curve

With AC bias, the recorded magnetisation follows the anhysteretic curve, which is memoryless. In the Jiles-Atherton formulation it is a Langevin function of the effective field:

```latex
M_{an} = M_s\,L\!\left(\frac{H + \alpha M_{an}}{a}\right), \qquad L(x) = \coth x - \frac{1}{x} \approx \frac{x}{3} - \frac{x^{3}}{45} \;\; (|x| \ll 1)
```

The small-signal slope is M\_s / (3a - α M\_s). For a plugin the implicit α term can be dropped and the curve normalised to unit slope:

```latex
y = \frac{3}{g}\,L(g\,x) \quad\text{or}\quad y = \frac{1}{g}\tanh(g\,x) \quad\text{or}\quad y = \frac{\sqrt{\pi}}{2g}\,\mathrm{erf}(g\,x)
```

The Rochester RE-201 model and the DAFX book chapter it follows use the error function. All three are odd, so they generate odd harmonics only. For a sine of amplitude A at the curve’s input the third-harmonic ratio is, to leading order:

```latex
\mathrm{HD}_3 \approx \frac{(gA)^2}{12} \;\;(\tanh,\ \mathrm{erf}), \qquad \mathrm{HD}_3 \approx \frac{(gA)^2}{60} \;\;(\text{Langevin})
```

Solved numerically, 3% third harmonic falls at gA = 0.63 for tanh, 0.62 for erf and 1.43 for the Langevin curve. Tape level conventions put maximum operating level at 3% third harmonic, so these numbers fix the mapping from the drive control to nominal level. The Langevin curve has the longest, softest knee of the three.

### Level 2: Jiles-Atherton hysteresis

[Chowdhury 2019](https://dafx2019.bcu.ac.uk/papers/DAFx2019_paper_3.pdf) builds a real-time tape model on the hysteresis theory of [Jiles and Atherton 1986](https://doi.org/10.1016/0304-8853%2886%2990066-1) (not read in full). In the paper’s words: “Using the Jiles-Atherton magnetisation model, the following differential equation describes magnetisation”. The equation, as given there, is:

```latex
\frac{dM}{dH} = \frac{(1-c)\,\delta_M\,(M_{an}-M)}{(1-c)\,\delta_S\,k - \alpha\,(M_{an}-M)} + c\,\frac{dM_{an}}{dH}
```

```latex
\delta_S = \mathrm{sign}(\dot H), \qquad \delta_M = \begin{cases} 1 & \mathrm{sign}(\delta_S) = \mathrm{sign}(M_{an}-M) \\ 0 & \text{otherwise} \end{cases}
```

Because M\_an depends on M through the effective field, the time-domain form needs the chain rule. With Q = (H + αM)/a:

```latex
\frac{dM}{dt} = \frac{\dfrac{(1-c)\,\delta_M\,(M_s L(Q) - M)}{(1-c)\,\delta_S\,k - \alpha\,(M_s L(Q) - M)}\,\dot H + c\,\dfrac{M_s}{a}\,L'(Q)\,\dot H}{1 - c\,\alpha\,\dfrac{M_s}{a}\,L'(Q)}, \qquad L'(x) = \frac{1}{x^{2}} - \coth^{2}x + 1
```

This last expression was re-derived here from the two equations above, because the tool that read the paper returned its version garbled. Check it against the paper’s equation 18 before coding.

Parameters the paper gives for ferric oxide tape:

| Symbol | Meaning | Value |
| --- | --- | --- |
| M\_s | saturation magnetisation | 3.5 × 10^5 A/m |
| a | anhysteretic shape | 22 kA/m |
| α | mean-field coupling | 1.6 × 10^-3 |
| k | pinning (about the coercivity) | 27 kA/m |
| c | reversible fraction | 0.17 |

With those values the anhysteretic small-signal slope is 5.3.

Numerical method in the paper: classical fourth-order Runge-Kutta, with the field derivative from a trapezoidal differentiator, and series expansions of L and L’ for |x| below 10^-4. Lower-order solvers were reported unstable at high frequency.

```latex
\dot H[n] = \frac{2}{T}\big(H[n] - H[n-1]\big) - \dot H[n-1]
```

That differentiator has a pole at z = -1 and rings at Nyquist if excited. A backward difference at the oversampled rate is a safer first choice.

### Bias

The paper adds the bias explicitly to the head current and filters it out afterwards. Its Sony TC-260 values are a 55 kHz bias at five times the signal amplitude, a 24 kHz low-pass and 16 times oversampling.

```latex
I_{head}[n] = I_{in}[n] + B\cos(2\pi f_{bias}\,nT)
```

Explicit bias is the expensive part. Level 1 is the limit of ideal bias, so the recommended path is Level 1 by default and Level 2 with explicit bias as an offline or high-quality mode. Running Level 2 without bias gives a dead zone around zero, which sounds like an under-biased machine and may be a useful character control.

### Scaling

The paper relates head current to field and magnetisation to playback voltage, with N turns, efficiency E, gap g, track width W and speed v:

```latex
H = \frac{N E\, I}{g}, \qquad V = N W E\, v\, \mu_0\, g\, M
```

In the plugin these collapse into an input gain that maps full scale to a chosen field, and an output gain equal to the reciprocal of the small-signal slope. Do not let output level scale with v; the real unit’s playback equalisation removes that dependence.

### A known objection

The Jiles-Atherton equation is integrated here along time at a fixed point, while on a real machine each element of tape passes the head once. A [developer forum discussion of the model](https://www.kvraudio.com/forum/viewtopic.php?p=7656365) notes that the equations as published have no dependence on tape speed. Treat Level 2 as a hysteretic waveshaper with plausible physics, not as a first-principles recording model.

## Head and tape losses

Playback loss depends on recorded wavelength, so its cutoff moves in proportion to tape speed and the echoes get darker as the Repeat Rate is turned down.

### Loss terms

Recorded wavelength and wavenumber follow from frequency f and speed v:

```latex
\lambda = \frac{v}{f}, \qquad k = \frac{2\pi f}{v}
```

Chowdhury 2019 gives the three classical losses for head-to-tape spacing d, coating thickness δ and playback gap g:

```latex
L_{spacing} = e^{-kd}, \qquad
L_{thickness} = \frac{1 - e^{-k\delta}}{k\delta}, \qquad
L_{gap} = \frac{\sin(kg/2)}{kg/2}
```

The spacing term is the result of [Wallace 1951](https://doi.org/10.1002/j.1538-7305.1951.tb03700.x) (not read in full). In decibels it is 20 log10(e) × 2π d/λ = 54.6 d/λ dB. The gap term has its first null where the wavelength equals the gap, at f = v/g. [Bertram 1994](https://doi.org/10.1017/CBO9780511623066) (not read in full) is the standard text for the derivations.

### Worked example at the RE-201 speed limits

Loss in dB for assumed geometry d = 2 µm, δ = 10 µm, g = 3 µm. The geometry is a guess, not RE-201 data.

| Speed | Frequency | Wavelength | Spacing | Thickness | Gap | Total |
| --- | --- | --- | --- | --- | --- | --- |
| 12 cm/s | 1 kHz | 120 µm | -0.9 | -2.2 | 0.0 | -3.1 |
| 12 cm/s | 5 kHz | 24 µm | -4.5 | -9.0 | -0.2 | -13.8 |
| 12 cm/s | 10 kHz | 12 µm | -9.1 | -14.4 | -0.9 | -24.4 |
| 40 cm/s | 1 kHz | 400 µm | -0.3 | -0.7 | 0.0 | -0.9 |
| 40 cm/s | 5 kHz | 80 µm | -1.4 | -3.2 | 0.0 | -4.6 |
| 40 cm/s | 10 kHz | 40 µm | -2.7 | -5.9 | -0.1 | -8.8 |

At these speeds thickness and spacing dominate and the gap term is negligible below 10 kHz. The gap nulls fall at 40 kHz and 133 kHz. A real machine’s record and playback equalisers lift the top end back, so the net response is flatter than this table; what survives is the dependence on speed.

### Implementation

The loss is a magnitude-only response. Two ways to realise it:

- Exact: sample the product of the three terms on a frequency grid and build a short linear-phase FIR (32 to 64 taps). Redesign it when the smoothed speed changes by more than about 1%, and crossfade between old and new.
- Cheap: a two-pole low-pass whose cutoff is proportional to speed, f\_c = κ v, with κ fitted to the exact curve’s -3 dB point. With the geometry above κ is roughly 8 kHz per m/s before equalisation, so expect to raise it to taste.

Around the loss filter, add a fixed band-pass for the record and playback electronics. The Rochester report used a second-order Chebyshev band-pass fitted to published curves but did not state its corner frequencies. Start at 80 Hz and 8 kHz.

Each pass round the loop applies the filter again. The n-th repeat has seen the response to the n-th power, which gives the progressive darkening of long feedback tails without any extra mechanism.

## Feedback loop

The loop is a saturating comb filter: the summed head outputs return to the record input through the Intensity gain, and the tape nonlinearity bounds the level when the linear loop gain exceeds one.

### Loop equations

With input u, record signal x, head outputs y\_k, mode gains m\_k (0 or 1), Intensity β, record filter R, tape nonlinearity N, playback filter P and tone filter T:

```latex
x(t) = N\Big\{ R\Big\{ u(t) + \beta\sum_{k=1}^{3} m_k\,T\{y_k\}(t) \Big\} \Big\}, \qquad
y_k(t) = P\{x\}\big(t - \tau_k(t)\big)
```

Linearising N to its small-signal gain of 1 gives the open-loop response:

```latex
G(f) = \beta\,R(f)\,P(f)\,T(f)\sum_{k} m_k\,e^{-j2\pi f\tau_k}
```

The loop is stable while |G(f)| < 1 at all f. For one head the phase condition is met at multiples of 1/τ\_k, so the threshold is:

```latex
\beta_{crit} = \frac{1}{\max_f\,|R(f)\,P(f)\,T(f)|}
```

With several heads the tap sum can reach the number of active heads at frequencies where the taps align, so the threshold is lower and the surviving modes are sparser. This matches the plugin manual’s remark that the oscillation point depends on the mode.

### Above threshold

The oscillation grows until the nonlinearity’s describing-function gain D(A) pulls the loop gain back to one. For the tanh curve with unit slope, to leading order:

```latex
\beta\,|RPT|\,D(A) = 1, \qquad D(A) \approx 1 - \frac{(gA)^{2}}{4}
```

The steady amplitude therefore rises smoothly from zero as β passes the threshold, which is what makes the control playable. Because the band-pass filters pick the surviving modes, runaway feedback settles into the mid-band howl associated with the unit. Changing tape speed during oscillation shifts its pitch by the ratio in the transport section, with no extra code.

### Practical points

- Map the Intensity knob so that β\_crit for a single head sits at about two thirds of its travel. The service notes set a trimmer so that repeats become self-sustaining at a marked knob position, though the marked position was not legible in the scanned text.
- Put a first-order high-pass at 20 to 30 Hz inside the loop to stop DC and subsonic build-up.
- Inject noise at about -80 dBFS at the record input so that oscillation can start from silence. The plugin manual notes that the modelled unit can oscillate with no input.
- The shortest delay is far longer than a host buffer, so there is no delay-free loop. Process sample by sample, or in blocks no longer than the shortest current delay.
- Whether the tone controls sit inside the loop on the hardware is not confirmed. Make it a compile-time switch and decide from the schematic.

## Spring reverb

The reverb uses the parametric model of Välimäki, Parker and Abel: chains of stretched allpass filters inside two feedback delay loops, which reproduce the chirped echoes of a spring without solving its mechanics. It runs in parallel with the echo.

### Physics the model has to imitate

A helical spring is strongly dispersive, so an impulse returns as a train of chirps; in Parker’s words, “the dispersivity of the spring bends the echoed impulses into chirps” ([Parker 2011](https://doi.org/10.1155/2011/646134)). [Bilbao and Parker 2009](https://www.pure.ed.ac.uk/ws/portalfiles/portal/12456049/Spring_Reverbation_A_Physical_Perspective.pdf) model the spring with coupled equations for motion along and across the wire, and observe: “The dispersion relation for this system is not a single-valued function of frequency.” The response splits at a transition frequency F\_C:

- Below F\_C: strong, highly dispersive echoes that carry most of the spring character.
- Above F\_C: weaker, faster-repeating, less dispersive echoes across the full band.

The paper gives an approximation for F\_C in terms of wire radius r, coil radius R, Young’s modulus E and density ρ:

```latex
F_C \approx \frac{3\,r}{16\sqrt{5}\,\pi R^{2}}\sqrt{\frac{E}{\rho}}
```

For the spring the paper measured (wire diameter 0.35 mm, coil diameter 4.6 mm, steel), this evaluates to 4.6 kHz. Parker notes that values above 5 kHz are rare in real units. The paper also gives an echo-period estimate that came through garbled; the form 4LR / (r √(E/ρ)), with L the unwound wire length, is dimensionally consistent and gives 51 ms for that spring. Confirm it in the paper before relying on it.

### Dispersion filter

The building block is a first-order allpass with its unit delay stretched to k samples, cascaded M times (equations as summarised in Parker 2011):

```latex
A(z) = \frac{a + z^{-1}}{1 + a z^{-1}}, \qquad H(z) = \left[\frac{a + z^{-k}}{1 + a z^{-k}}\right]^{M}
```

Its group delay in samples is:

```latex
D(\omega) = \frac{k M\,(1 - a^{2})}{1 + 2a\cos(\omega k) + a^{2}}
```

For a > 0 the delay is largest where cos(ωk) = -1, the first such point being f = f\_s / (2k). Choosing k puts that peak at the transition frequency:

```latex
k \approx \frac{f_s}{2 F_C}, \qquad D_{\max} = kM\,\frac{1+a}{1-a}, \qquad D_{\min} = kM\,\frac{1-a}{1+a}
```

At 44.1 kHz, F\_C = 4.6 kHz gives k = 4.8 and F\_C = 2.5 kHz gives k = 8.8, so k needs a fractional part. The original paper handles that with an interpolating allpass in place of the pure delay; that detail is from memory and should be checked. The published chain lengths are M = 100 for the low loop and M = 200 for the high loop.

### Loop structure

Two loops run in parallel and are summed with the dry signal.

| Loop | Contents | Role |
| --- | --- | --- |
| C\_lf | delay line, stretched allpass chain (M = 100), loop gain, then a low-pass at F\_C | main chirps below the transition frequency |
| C\_hf | delay line, allpass chain (M = 200), loop gain | weaker full-band chirps |

The delay line in each loop is modulated slowly at random to smear the otherwise exact echo spacing; the journal abstract says “A delay line is modulated with a strongly correlated random-number sequence” ([Välimäki, Parker and Abel 2010](https://aes2.org/publications/elibrary-page/?id=15511)) (not read in full). Loop gain follows from the wanted decay time and the total loop delay T\_loop in seconds:

```latex
g = 10^{-3\,T_{loop}/T_{60}}
```

A 50 ms loop and a 2 s decay give g = 0.84.

### Cost

Parker 2011 reports that the straightforward structure costs about 1023 multiplications per sample and reduces it to about 355 by running the low loop at a quarter of the sample rate and splitting bands so the allpass chains do less work. Use the plain version first; one spring is well within budget.

### Fitting it to the RE-201

The tank’s spring count, F\_C and decay time are not established here. Start with two spring models in parallel, F\_C of 3.5 and 4.3 kHz, echo periods of 40 and 55 ms and a 2 s decay, then adjust against a recording. [Bilbao and Parker 2010](https://doi.org/10.1109/tasl.2009.2031506) (not read in full) is the route to a finite-difference model if the parametric one falls short.

## Preamp and tone controls

The input stage is a gain followed by a soft clipper, and the tone controls are a pair of first-order shelving filters on the echo path. Neither is a circuit model.

### Input stage

The service notes give about 9 dB of gain from the instrument input (-24 dBm) to the echo output (-15 dBm). Model the stage as a gain G\_in and a mild odd-plus-even clipper ahead of everything else, so that it colours the dry feed to the tape and the reverb alike:

```latex
y = \tanh\!\big(G_{in}\,x + b\big) - \tanh(b)
```

The offset b (start at 0.1) adds a little second harmonic, as a single-ended transistor stage would. The plugin manual states that input clipping affects both echo and reverb tone, which fixes this stage’s position at the front.

### Tone controls

The Rochester report identifies a buffered Baxandall-type circuit with its crossover near 750 Hz, and the service notes give +10 dB at 100 Hz and at 5 kHz at full boost. A symmetric first-order low shelf and high shelf with linear gain G reproduce that:

```latex
H_{LS}(s) = \frac{s + \sqrt{G}\,\omega_0}{s + \omega_0/\sqrt{G}}, \qquad
H_{HS}(s) = \frac{\sqrt{G}\,s + \omega_0}{s/\sqrt{G} + \omega_0}
```

Both have gain G at their far end, unity at the other and √G at ω\_0. Discretise with the bilinear transform, pre-warped at ω\_0:

```latex
s \leftarrow \frac{\omega_0}{\tan(\omega_0 T/2)}\cdot\frac{1 - z^{-1}}{1 + z^{-1}}
```

Start with ω\_0 / 2π = 300 Hz for bass and 2 kHz for treble, and a knob range of ±10 dB with no effect at centre. Whether the hardware cuts as far as it boosts is not established; the plugin manual says only that both controls cut or boost and are flat at 12 o’clock.

## Implementation

Build it as a per-sample loop at the host rate, with only the tape nonlinearity oversampled, and prototype in Python or Faust before committing to a C++ plugin framework such as JUCE.

### Per-sample order of operations

```text
# control rate (every 32 samples)
v_target = speed_from_knob(repeat_rate)
v_mean   = motor_lag(v_target)            # asymmetric one-pole
update_loss_filter(v_mean)                # cutoff proportional to speed

# audio rate
eps   = flutter(v_mean)                   # sinusoids + low-pass noise
v     = v_mean * (1 + eps)
X    += v / fs                            # cumulative tape position

u     = preamp(in)                        # gain + soft clip
fb    = intensity * tone(sum_k m[k] * y[k])   # y[k] from previous sample
rec   = tape_nl(record_eq(u + fb + noise))    # oversampled inside
write(sig_buf, rec); write(pos_buf, X)

for k in heads:
    r[k] = advance_and_correct(r[k], X, d[k])
    y[k] = playback_loss(interp(sig_buf, r[k]))

echo  = tone(sum_k m[k] * y[k])
verb  = spring(u)
out   = dry * in + echo_vol * echo + reverb_vol * verb
```

The one-sample delay on the feedback path is harmless because the shortest tape delay is thousands of samples.

### Oversampling

| Stage | Rate | Reason |
| --- | --- | --- |
| Preamp clipper | 2× | mild, mostly low-order harmonics |
| Tape, Level 1 | 4×, or 2× with antiderivative antialiasing | static odd nonlinearity inside a loop, so aliases recirculate |
| Tape, Level 2 without bias | 8× | Runge-Kutta stability at high frequency |
| Tape, Level 2 with 55 kHz bias | 16× | value used by Chowdhury 2019 |
| Delay line, loss, tone, spring | 1× | linear |

Use linear-phase half-band filters for the resamplers and report their latency to the host. The dry path needs the same latency.

### Parameter smoothing

- Repeat Rate is smoothed by the motor model and by nothing else. Extra smoothing would change the pitch-glide behaviour.
- Intensity, volumes and tone gains: one-pole smoothing with a 20 ms time constant.
- Mode changes: crossfade the head gains m\_k over 10 ms. Do not reset the read pointers.

### Numerical hygiene

- Flush denormals in the loop filters and the spring’s allpass chains.
- Keep the tape position in double precision; everything else can be single.
- Seed the flutter noise generator per instance so two instances do not wobble in step.
- Clamp the read pointer correction to a fraction of a sample per sample to avoid clicks if the buffer is disturbed.

### Parameters

| Control | Range | Default | Maps to |
| --- | --- | --- | --- |
| Mode | 1 to 12 | 1 | head gains, reverb enable |
| Repeat Rate | 0 to 1 | 0.5 | target speed, 0.12 to 0.40 m/s, exponential |
| Intensity | 0 to 1 | 0.3 | loop gain, 0 to about 1.5 × threshold |
| Echo Volume | 0 to 1 | 0.5 | echo output gain |
| Reverb Volume | 0 to 1 | 0.3 | reverb output gain |
| Bass | -10 to +10 dB | 0 | low shelf gain |
| Treble | -10 to +10 dB | 0 | high shelf gain |
| Input | -12 to +24 dB | 0 | preamp gain |
| Wow and flutter | 0 to 1 | 0.3 | scales all disturbance depths |
| Tape drive | -12 to +12 dB | 0 | level into the tape curve |

The last two do not exist on the hardware. They expose the two quantities most likely to need adjusting by ear.

### Module list

- TapeTransport: motor lag, flutter generator, position accumulator.
- TapeDelay: signal and position buffers, three read heads, interpolation.
- TapeMagnetics: record filter, Level 1 or Level 2 nonlinearity, oversampler.
- PlaybackLoss: speed-tracking low-pass and fixed band-pass, one instance per head.
- ToneStack: two shelves.
- SpringReverb: one or more two-loop spring models.
- Preamp, ModeMatrix, ParameterSmoother.

Each module has a pure process function and no knowledge of the host, so the same code runs in the Python prototype (via a binding) and in the plugin.

### Licence note

Chowdhury’s reference implementation, [AnalogTapeModel](https://github.com/jatinchowdhury18/AnalogTapeModel), is released under GPLv3. Reading it is fine; copying code from it puts the plugin under the same licence.

## Calibration and test plan

Every block has a closed-form prediction in this document, so the model can be verified against its own maths before any hardware is involved.

### Model self-tests

| Test | Stimulus | Pass condition |
| --- | --- | --- |
| Static delay | impulse, constant speed, flutter off | each head’s delay equals d\_k / v within 0.01 sample |
| Speed step | 1 kHz tone, step the target speed | echo pitch ratio equals v(t) / v(t - τ) and returns to 1 after one delay time |
| Flutter transfer | single flutter sinusoid at frequency F | pitch deviation gain equals 2 sin(π F τ\_k) |
| Saturation | 1 kHz tone, stepped level, loop open | third harmonic follows the leading-order formula and hits 3% at the predicted drive |
| Loss tracking | sine sweep at 0.12 and 0.40 m/s | -3 dB point scales by the speed ratio |
| Loop threshold | noise burst, sweep Intensity | sustained oscillation begins at the predicted β\_crit |
| Spring chirps | impulse into the reverb | spectrogram shows chirps turning at F\_C, spaced by the loop delay |
| Decay | impulse into the reverb | measured T60 within 10% of the value used to set g |
| Aliasing | 5 kHz tone at high drive | aliased components below -80 dB relative to the fundamental |

### Measurements to take if the hardware is available again

- [ ] Delay of each head at both ends of the Repeat Rate knob, by impulse. Gives the head ratios and the speed range.
- [ ] Step response of delay time to a fast knob turn, both directions. Gives the motor time constants.
- [ ] 30 s of 3.15 kHz tone through each head at three speeds. Gives the flutter spectrum and its scaling with speed.
- [ ] 1 kHz tone at stepped input levels, single echo, Intensity at zero. Gives the saturation curve.
- [ ] Sine sweep at low level through each head at three speeds. Gives the net echo frequency response.
- [ ] Sweep with bass and treble at minimum, centre and maximum. Gives the tone curves.
- [ ] Impulse or sweep in reverb-only mode. Gives F\_C, echo period and decay time.
- [ ] Intensity position at which each mode starts to self-oscillate.

Record at 96 kHz, capture the dry signal on a second channel, and note the tape’s age. One afternoon covers the list.

## What is unverified

The architecture and the maths are sound as a design, but several numbers and two equations need checking against primary sources before they are treated as facts.

### How the sources were read

The open-access papers were read through an automatic summary of their text, not the text itself. Equations, numbers and the short quotations taken from Chowdhury 2019, Parker 2011, Bilbao and Parker 2009, Mikkonen et al. 2023 and the Rochester report should be checked against the PDFs. Seven sources were seen only as abstracts or through other papers: Arnardottir et al. 2008, Välimäki et al. 2010, the DAFX book chapter, Zavalishin and Parker 2018, Wallace 1951, Jiles and Atherton 1986 and Bertram 1994. AES6-2008 was seen as its published abstract.

### Items to confirm

- [ ] The time-domain Jiles-Atherton equation, against equation 18 of Chowdhury 2019.
- [ ] The echo-period formula for a spring, against Bilbao and Parker 2009.
- [ ] The fractional stretch factor and the low-pass in the low loop, against Välimäki, Parker and Abel 2010.
- [ ] Head distances and speed range, by measurement. The 1 : 1.90 : 2.75 ratio comes from a plugin manual.
- [ ] Motor time constants. The only source is a student report whose definition is ambiguous.
- [ ] Bias frequency of the RE-201. Not found in the legible part of the service notes.
- [ ] Where the tone controls sit relative to the feedback tap, from the schematic.
- [ ] Where the reverb is fed from and whether echoes pass through it, from the schematic.
- [ ] Spring tank type, spring count and decay time.
- [ ] Tape coating thickness, head gap and spacing for the RE-201 and its RT-1 tape.
- [ ] The convention that maximum operating level is defined at 3% third harmonic. Stated from memory.

### Stated from first principles here, not from a source

The implicit delay relation and pitch ratio, the read-pointer update, the flutter-to-pitch comb response, the harmonic distortion and describing-function expansions, the loop threshold, the peak-delay condition for the stretched allpass and the shelf filter forms were derived for this document. The harmonic distortion figures, the loss table, the spring F\_C value and the loop gain example were computed numerically.

### Not found

An Aalto thesis on neural modelling of the Space Echo was mentioned earlier in this project from memory. No such thesis turned up in the search, so it is not cited. The nearest confirmed work is Mikkonen et al. 2023, which models a reel-to-reel deck.

## References

| Source | Used for | Read |
| --- | --- | --- |
| [Arnardottir, Abel and Smith 2008, A Digital Model of the Echoplex Tape Delay, AES Convention 125, paper 7649](https://aes2.org/publications/elibrary-page/?id=14800) | flutter model structure | abstract only |
| [Välimäki, Bilbao, Smith, Abel, Pakarinen and Berners 2011, Virtual Analog Effects, in DAFX: Digital Audio Effects, 2nd ed.](https://doi.org/10.1002/9781119991298.ch12) | Space Echo signal flow | excerpt only |
| [Abel 2010, CCRMA DSP seminar abstract on Echoplex and Space Echo models](https://chrischafe.stanford.edu/events/dynamic-motion-of-corrugated-ribbon-in-ribbon-microphone-echoplex-and-spaceecho-models) | how the Space Echo sets delay | abstract |
| [Downing and Terjesen 2016, Real-Time Digital Modeling of the Roland Space Echo, University of Rochester ECE 472 project](https://hajim.rochester.edu/ece/sites/zduan/teaching/ece472/projects/2016/Downing_Terjesen_paper.pdf) | RE-201 measurements | summary of full text |
| [Roland 1978, RE-201/RE-101 Service Notes](https://archive.org/stream/Roland_RE-101_RE-201_Service_Manual/Roland_RE-101__RE-201_Service_Manual_djvu.txt) | speed, bias, levels, tone | summary of OCR text |
| [Universal Audio, Roland RE-201 Space Echo plugin manual](https://help.uaudio.com/hc/en-us/articles/33538271334164-Roland-RE-201-Space-Echo-Manual) | delay ranges, modes, control behaviour | summary of full text |
| [Boss, Space Echo Sounds and How to Use Them](https://articles.boss.info/?p=29094) | head spacing remark | excerpt |
| [Chowdhury 2019, Real-Time Physical Modelling for Analog Tape Machines, DAFx-19](https://dafx2019.bcu.ac.uk/papers/DAFx2019_paper_3.pdf) | hysteresis, losses, bias, solver | summary of full text |
| [Jiles and Atherton 1986, Theory of ferromagnetic hysteresis, J. Magn. Magn. Mater. 61, 48-60](https://doi.org/10.1016/0304-8853%2886%2990066-1) | hysteresis theory | abstract only |
| [Wallace 1951, The reproduction of magnetically recorded signals, Bell Syst. Tech. J. 30, 1145-1173](https://doi.org/10.1002/j.1538-7305.1951.tb03700.x) | spacing loss | not read |
| [Bertram 1994, Theory of Magnetic Recording, Cambridge University Press](https://doi.org/10.1017/CBO9780511623066) | background text | not read |
| [Mikkonen, Wright, Moliner and Välimäki 2023, Neural Modeling of Magnetic Tape Recorders, DAFx-23](https://doi.org/10.48550/arXiv.2305.16862) | delay-trajectory measurement, scale of flutter | summary of full text |
| [AES6-2008, Method for Measurement of Weighted Peak Flutter](https://aes2.org/standards-store/?id=15) | flutter metric | abstract only |
| [Zavalishin and Parker 2018, Efficient Emulation of Tape-Like Delay Modulation Behavior, DAFx-18](https://dafx.de/paper-archive/details/HeLd0OAtZr6hPw_63LViZg) | constant-cost tape delay | abstract only |
| [Välimäki, Parker and Abel 2010, Parametric Spring Reverberation Effect, J. Audio Eng. Soc. 58, 547-562](https://aes2.org/publications/elibrary-page/?id=15511) | spring reverb model | abstract, plus Parker 2011’s summary |
| [Parker 2011, Efficient Dispersion Generation Structures for Spring Reverb Emulation, EURASIP J. Adv. Signal Process.](https://doi.org/10.1155/2011/646134) | allpass equations, cost | summary of full text |
| [Bilbao and Parker 2009, Spring Reverberation: A Physical Perspective, DAFx-09](https://www.pure.ed.ac.uk/ws/portalfiles/portal/12456049/Spring_Reverbation_A_Physical_Perspective.pdf) | spring physics, F\_C | summary of full text |
| [Bilbao and Parker 2010, A Virtual Model of Spring Reverberation, IEEE Trans. Audio Speech Lang. Process.](https://doi.org/10.1109/tasl.2009.2031506) | finite-difference alternative | not read |
| [Chowdhury, AnalogTapeModel source code](https://github.com/jatinchowdhury18/AnalogTapeModel) | reference implementation | repository page |

DOIs were resolved against Crossref on the date above. The AES and DAFx items have no DOI and link to their archive pages.
