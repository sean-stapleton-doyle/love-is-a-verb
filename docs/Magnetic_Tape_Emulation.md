# Magnetic Tape Emulation: A Technical & Mathematical Reference

*A "North Star" reference for building a flexible, accurate tape-emulation plugin. Organized as physics → DSP modelling → subjective/practical guidance, with equations, numeric ranges, and pointers to primary literature.*

## TL;DR
- Tape emulation decomposes into a physically-motivated chain — **record-head field → magnetic hysteresis (the core nonlinearity) → playback differentiation (dΦ/dt, +6 dB/oct) and frequency-domain loss effects → time-varying delay (wow/flutter) → additive/modulation noise** — and the best-documented open physical model is Jatin Chowdhury's *"Real-Time Physical Modelling for Analog Tape Machines"* (DAFx-19, pp. 292–298; a model of the Sony TC-260), implemented in the open-source CHOWTapeModel/AnalogTapeModel repo, which solves the Jiles-Atherton hysteresis ODE numerically at heavy oversampling.
- The single hardest DSP problem is the **stateful nonlinearity** (Jiles-Atherton): it generates high-frequency content across the whole spectrum, forcing either heavy oversampling (Chowdhury's real-time build uses **16×**; he found 32× suppresses aliasing to ~−72 dB) or **antiderivative antialiasing (ADAA)** extended to stateful systems by Holters (DAFx-19); the wow/flutter delay line needs a good fractional-delay interpolator (Thiran allpass or Lagrange).
- One architecture can span **"pristine 30 ips half-inch Studer" → "trashed microcassette dictaphone"** by exposing physically-meaningful parameters (tape speed, head gaps, spacing, thickness, Ms/coercivity, bias level, flutter depth/spectrum, noise levels). Pristine machines minimize loss/flutter/noise; "flattering" tape adds low-order odd-harmonic saturation + head-bump low-end bloom + gentle HF rolloff + transient softening; "destroyed" tape maximizes flutter, dropouts, spacing loss, azimuth HF loss and modulation noise.

---

## Key Findings

1. **The canonical physical chain** (Chowdhury, DAFx-19): record head → Karlqvist field equation; tape → Jiles-Atherton magnetization ODE; play head → V ∝ dΦ/dt (6 dB/octave rise) × frequency-domain loss terms (spacing, thickness, gap); transport → modulating delay line for flutter. Bias is summed before hysteresis; a de-bias lowpass and playback EQ follow.
2. **Hysteresis is the heart of the "tape sound"** and hardest to compute. Jiles-Atherton is a 5-parameter (Ms, a, α, k, c) first-order ODE. Alternatives: Preisach (more accurate, heavier), Coleman-Hodgdon/Duhem, memoryless waveshaping (cheap, less faithful), and neural/RNN (data-driven).
3. **Loss effects have closed-form frequency equations** — Wallace spacing loss (≈54.6 dB per wavelength of separation), thickness loss, and the gap-loss sinc — all scaling with tape speed via wavelength λ = v/f.
4. **Wow & flutter = a time-varying fractional delay**; measurement is standardized (DIN 45507 / IEC 386 / NAB / JIS at 3.15 or 3 kHz). Real machines range ~0.03% (pro reel-to-reel) to >0.25% (8-track).
5. **Plugin makers split** between "flexibility over single-machine fidelity" (u-he Satin is explicitly a "toolkit"; Airwindows ToTape targets transparent realism) and "single-machine authenticity" (UAD Studer A800, Ampex ATR-102).

---

## Details

### 1. Overall Signal Chain & Processing Order

Chowdhury's continuous-time decomposition treats the recorder as three cascaded processors: **record head, tape magnetization, play head.** The real-time data flow:

```
x[n] → [×M oversample] → (+ HF bias) → H_record → Hysteresis (J-A ODE)
      → z^−τ (flutter delay) → H_play(v) [loss FIR + de-bias LP + EQ]
      → [÷M downsample] → y[n]
```

Recommended ordering (record vs playback path):
- **Record path:** input/record EQ → add HF bias → record-head field conversion → hysteresis (magnetization).
- **Playback path:** playback differentiation (6 dB/oct) → speed-dependent loss FIR (spacing/thickness/gap) → de-bias lowpass → playback EQ (NAB/IEC/AES) → wow/flutter delay → noise addition → output.

Flutter can be applied at the magnetization stage or the playback stage; Chowdhury places the modulating delay between hysteresis and play head.

### 2. The Record Head — Karlqvist Field Equation

For head gap length g and deep-gap field H₀, the field in the tape coating at along-track position x and depth y (Karlqvist approximation):

**Hₓ(x,y) = (H₀/π)·[ arctan((g/2 + x)/y) + arctan((g/2 − x)/y) ]**

**H_y(x,y) = (H₀/2π)·ln( [((g/2) − x)² + y²] / [((g/2) + x)² + y²] )**

with deep-gap field **H₀ = N·E·I / g** (N = coil turns, E = head efficiency, I = current, g = gap). Head efficiency E = 1 / (1 + (l·A_g)/(µ_r·g·∫_core dl/A(l))).

Typical values (Chowdhury DAFx-19 §3.2.1): record gap **2.5–12 µm**, play-head gap **1.5–6 µm**, **N ≈ 100 turns**, **E ≈ 0.1**. In the simplest zero-dimensional model Hy ≡ 0 and Hx ≡ H₀, so **H(t) = N·E·I(t)/g**. Karlqvist (1954) is the historical foundation of recording-head theory; for a modern review see Tannous, *"The Karlqvist approximation revisited,"* arXiv:1504.07625, and Bertram, *Theory of Magnetic Recording* (Cambridge, 1994).

### 3. Magnetic Hysteresis — The Jiles-Atherton Model

Core magnetization ODE (Jiles & Atherton, *"Theory of Ferromagnetic Hysteresis,"* J. Magn. Magn. Mater. **61**(1–2):48–60, 1986, doi:10.1016/0304-8853(86)90066-1):

**dM/dH = [(1−c)·δ_M·(M_an − M)] / [(1−c)·δ·k − α·(M_an − M)] + c·(dM_an/dH)**

where:
- **M_an = Ms·L((H + αM)/a)** — anhysteretic magnetization,
- **L(x) = coth(x) − 1/x** — Langevin function; L′(x) = 1/x² − coth²(x) + 1,
- **δ = +1 if H increasing, −1 if decreasing**,
- **δ_M = 1 if δ and (M_an−M) share sign, else 0**.

The **five parameters** (with Chowdhury's ferric-oxide values):
- **Ms** — saturation magnetization; ferric oxide (γ-Fe₂O₃) ≈ **3.5×10⁵ A/m**.
- **a** — anhysteretic shape / "drive"; ≈ **22 kA/m**.
- **α** — inter-domain coupling (mean-field); ≈ **1.6×10⁻³**.
- **k** — loop width, ≈ coercivity Hc for soft materials; ferric-oxide Hc ≈ **27 kA/m**.
- **c** — ratio of normal to anhysteretic initial susceptibility; ≈ **0.17**; controls loop width.

Chowdhury's practical intuition mapping (Medium, *Complex Nonlinearities Ep. 3: Hysteresis*): S≈saturation level, a/S≈drive, c≈loop width (apply makeup gain since width interacts with apparent saturation). Crucially, the hysteresis curve is **dynamic** — its shape changes with input amplitude, so saturation is audible even at low levels (unlike memoryless saturators). It produces predominantly **odd (3rd) harmonics that extend across nearly the whole audible spectrum** (still above −60 dB near the top), which is why aliasing is severe.

**Numerical solution.** Recast as dM/dt = f(t, M, u), u = [H, Ḣ]:
- **Runge-Kutta 4** (explicit; Chowdhury's DAFx choice, linear interpolation for half-sample k₂/k₃). RK2 used in his Medium articles.
- **Trapezoidal rule** for Ḣ: Ḣ(n) = (2/T)(H(n) − H(n−1)) − Ḣ(n−1). Without oversampling this is **unstable at Nyquist**.
- **Newton-Raphson implicit** solvers (trapezoidal/backward-Euler discretization) appear in later CHOWTape versions for stability at lower oversampling.

Numerical care: near zero use L(x)≈x/3, L′(x)≈1/3 for |x|<10⁻⁴; coth is costly, so approximate tanh via Lambert continued fraction **tanh(x) ≈ x/(1 + x²/(3 + x²/(5 + x²/7)))**.

**Oversampling / aliasing.** Chowdhury: **32× oversampling suppresses aliasing to ~−72 dB regardless of curve shape**; the DAFx real-time build used **16×** (also needed to represent the TC-260's 55 kHz bias — a minimum 3× just to represent bias, then more for the nonlinearity). Reference: Holters & Zölzer, *"Circuit simulation with inductors and transformers based on the Jiles-Atherton model of magnetization"* (2016) for the ODE-in-audio discretization; Jiles, Thoelke & Devine, IEEE Trans. Magn. **28**(1):27–35, 1992 for parameter determination.

### 4. Alternatives to Jiles-Atherton

- **Preisach model** — phenomenological superposition of relay hysterons; generally **more accurate** than J-A (esp. minor loops) but heavier and requires Everett-function identification from measured centered loops. History-dependent (Preisach-type memory) vs J-A's Duhem-type directional memory. (Benabou et al., *J. Magn. Magn. Mater.* 261:139–160, 2003 — direct FE comparison.)
- **Coleman-Hodgdon / Duhem models** — rate-independent constitutive ODEs; simpler than J-A. (Coleman & Hodgdon 1986/87.)
- **Tellinen, Prandtl-Ishlinskii, Bouc-Wen, D-D-D** — other options; see the review Mörée & Leijon, *"Review of Hysteresis Models for Magnetic Materials,"* Energies 16(9):3908, 2023.
- **Memoryless waveshaping** (tanh/polynomial) — cheap; lacks loop/state behavior (no amplitude-dependent dynamic curve, no history-driven even-order asymmetry). Good for "flavor," poor for fidelity.
- **Neural / differentiable** — Mikkonen, Wright, Moliner & Välimäki, *"Neural Modeling of Magnetic Tape Recorders,"* DAFx-23 (arXiv:2305.16862): RNN for the hysteretic nonlinearity + separate diffusion U-nets for delay trajectory and noise; trained partly on CHOWTape-generated data. Kaloinen, *"Neural Modeling of the Audio Tape Echo Effect,"* MSc, Aalto 2022. ADAA has been extended to RNNs (DAFx-25). Trades interpretability/controllability for data-driven accuracy.

### 5. The Play Head — Differentiation and Loss Effects

**Ideal playback voltage** ∝ rate of change of flux: V(x) ∝ N·W·E·v·µ₀·∫∫ h⃗·M⃗ — i.e. **dΦ/dt**, giving the characteristic **+6 dB/octave rising response** the playback EQ must undo. Zero-D form: V(t) = N·W·E·v·µ₀·g·M(t).

**Frequency-domain loss terms** (wavenumber k = 2πf/v):

**V(t) = V₀(t)·[e^(−k·d)]·[(1 − e^(−k·δ))/(k·δ)]·[sin(k·g/2)/(k·g/2)]**

- **Spacing loss** e^(−kd): the **Wallace equation**. In dB, **loss = 54.6·(d/λ) dB** — "55 dB per wavelength" of head-to-tape separation d. Per the Stanford CCRMA/Jay McKnight lecture (citing Finn Jorgensen, *Complete Handbook of Magnetic Recording*, p.153, formula from R.L. Wallace Jr.): "spacing loss can be expressed as 54.6 dB/wavelength·distance, meaning that almost 60 dB of dropout is produced if the tape is separated from the head by the wavelength of the signal of interest [~19 µm @ 20 kHz & 15 ips]." Dominates HF dropouts.
- **Thickness loss** (1 − e^(−kδ))/(kδ): thicker coatings lose more HF (deep magnetization poorly resolved).
- **Gap loss** sin(kg/2)/(kg/2): a sinc; **output nulls when recorded wavelength = play-head gap length** (half-cycles cancel), first null at λ = g.
- **Self-demagnetization** (not in the above sinc chain) attenuates short wavelengths inside the medium at high recorded densities.

All losses scale with **tape speed** via λ = v/f. Example 15 kHz wavelengths: 3.75 ips ≈ 6.35 µm, 7.5 ips ≈ 12.7 µm, 15 ips ≈ 25.4 µm, 30 ips ≈ 50.8 µm. Faster tape = longer wavelength = less HF loss, better HF response and SNR (why 30 ips is "cleaner"). Chowdhury implements loss as a **speed-dependent FIR** (IDFT of the loss transfer function, order ~100). His documented test parameters: **spacing 20 µm, gap 5 µm, thickness 35 µm, 15 ips**.

**Head bump / LF fringing.** At low frequencies the whole head (not just the gap) collects flux; when recorded wavelength ≈ pole-piece dimensions, response ripples (a "bump" of ~+2 dB, then ~+1 dB, halving each time). Because it's wavelength-dependent, the bump frequency **scales with speed**: each doubling of tape speed moves it (and the LF rolloff) up an octave — so **15 ips has lower/better bass extension than 30 ips** (a counterintuitive but important behavior to model). Alignment convention: 50 Hz @15 ips / 100 Hz @30 ips (Ampex); 60 Hz @15 ips (Otari/Studer).

### 6. Tape Saturation, Compression & AC Bias

- **AC bias** adds an inaudible HF current to linearize the transfer curve and avoid the zero-crossing "deadzone." Typical bias frequencies: 40–150 kHz overall; **Studer up to 150 kHz, Telefunken M15A 131 kHz, Revox B77/PR99 120 kHz, cassette decks ~85–105 kHz** (Chowdhury's TC-260 used 55 kHz). Chowdhury: I_head(n) = I_in(n) + B·cos(2π f_bias nT), B roughly an order of magnitude above signal; a de-bias lowpass recovers audio.
- **Anhysteretic curve** — the effectively linearized magnetization the biased signal follows (the M_an term in J-A).
- **Over/under-bias tradeoff:** increasing bias raises LF sensitivity and lowers distortion up to an optimum, then reduces HF sensitivity (HF loss) — because HF then prints too deep in the coating to be resolved by the play gap. Under-bias exaggerates HF but raises distortion/noise. Optimum bias is a compromise (e.g. "3 dB overbias at 10 kHz" for Ampex 456; some use +4 dB overbias at 6 kHz). This is why **bias affects frequency response**.
- **MOL / SOL:** MOL (Maximum Output Level) = level (315/400 Hz or 1 kHz) where **3rd-harmonic THD reaches 3%**; SOL (Saturation Output Level) = HF (10 kHz) saturation ceiling. Higher MOL → louder/cleaner bass + better SNR; higher SOL → cleaner "air."
- **Harmonic character:** symmetric AC-biased tape → predominantly **odd (3rd) harmonic** soft-compression; asymmetry (DC offset, bias imbalance) adds even harmonics.
- **Formulations** differ in coercivity, Ms, MOL/SOL. Cassette types: **Type I ferric** (~360–380 Oe, 120 µs EQ), **Type II chrome/cobalt** (~490–700 Oe, 70 µs, higher SOL/lower hiss), **Type III ferrichrome**, **Type IV metal** (~1100 Oe, highest MOL/SOL). Bias current: Type II ≈150%, Type IV ≈250% of Type I.

### 7. Wow, Flutter & Scrape Flutter — Time-Varying Delay Modelling

- **Wow** = slow pitch fluctuation (**sub-4 Hz**, capstan/reel eccentricity); **flutter** = faster (a few Hz to hundreds of Hz, from rollers/tape motion); **scrape flutter** = high-frequency (~kHz) longitudinal vibration from stick-slip across heads/guides.
- **Modeling:** a **modulating fractional delay line**. Delay modulation produces FM/pitch shift and **sidebands** around each signal component — the audible "warble" and the mechanism of tape flanging. Chowdhury characterized real flutter by recording a **1000-pulse train** through the machine and deriving a periodic delay-trajectory function (method after Arnardottir, Abel & Smith, *"A Digital Model of the Echoplex Tape Delay,"* AES 125, 2008).
- **Fractional-delay interpolation** (Laakso, Välimäki, Karjalainen & Laine, *"Splitting the Unit Delay,"* IEEE SP Mag 1996; Smith, CCRMA):
  - **Linear** — cheap, but amplitude/HF error.
  - **Lagrange (FIR)** — 3rd-order common; good phase linearity; Farrow structure allows continuous delay change.
  - **Thiran allpass (IIR)** — maximally-flat group delay, flat magnitude; excellent at low/mid frequencies; but transients on coefficient change and stable only for D > N−1.
  - **Windowed-sinc** — highest quality, most expensive.
  - **Spline** — smooth, moderate cost.
  For continuously modulated delays, use allpass transient-suppression techniques (Välimäki) or Lagrange/Farrow.
- **Measurement standards:** DIN 45507, IEC 386, NAB, JIS, CCIR 409-3, AES6-2008 share a common weighting filter + slow quasi-peak detector; test tone **3.15 kHz** (or 3 kHz for JIS/NAB). Reported as weighted RMS or weighted peak (DIN).
- **Typical values (weighted):** pro reel-to-reel ~0.02–0.06%; best hi-fi cassette (Nakamichi Dragon, 1982) **±0.019% WRMS / ±0.04% DIN** (independent tests ~0.014% RMS / 0.028% peak forward); 8-track ~0.25%; microcassette far worse (slow speed). Scrape flutter also drives **modulation noise** (§9).

### 8. Degraded / "Decayed" Tape vs "Flattering" Tape

**Physical degradation mechanisms:**
- **Print-through:** adjacent layers magnetically imprint → pre/post-echo of loud transients; worse with thin tape, heat, time.
- **Dropouts:** brief loss from oxide voids/debris/asperities raising head-tape spacing (spacing-loss spikes).
- **Oxide shedding / binder hydrolysis / sticky-shed syndrome (SSS):** polyurethane binder absorbs moisture (hydrolysis), turns gummy, sheds oxide, squeals (stick-slip), clogs heads → **HF loss + level instability**. Especially back-coated tapes ~early-1970s–late-1980s (Ampex 456/457, 3M 206/207). Temporarily reversible by baking. (Hess, *"Tape Degradation Factors and Challenges in Predicting Tape Life."*)
- **Aging of remanence:** gradual output loss (esp. some chrome tapes) → can cause **NR mistracking**.
- **Azimuth error:** head-gap misalignment → progressive HF loss + stereo phase error, proportional to error × wavelength.
- **Worn transports:** increased wow/flutter and scrape flutter.

**What CLEANS UP vs DEGRADES:** Clean/"pristine" = high speed (30 ips), wide tape, good head contact (minimal spacing), well-biased, low flutter, low noise. **"Flattering"** (desirable) = low-order odd-harmonic saturation, gentle HF rolloff, **head-bump low-end bloom**, transient softening, "glue." **"Destroyed"** = heavy flutter/wow, dropouts, large spacing loss, high modulation noise, azimuth HF loss, print-through. The flexible model spans this continuum by scaling loss/flutter/noise/hysteresis parameters within one architecture.

### 9. Noise Modelling

- **Bias/erase (DC) noise & hiss:** filtered white/pink noise — the fundamental floor. Erased-tape spectrum is well formulated (Daniel, *"Tape Noise in Audio Recording,"* JAES 20(2):92–99, 1972).
- **Modulation noise:** appears **only with signal present** and tracks its level — sidebands broadening the carrier's spectral base (a "bell" around the tone). Two components: an **amplitude-modulation** part (tape asperity, roughly invariant with carrier frequency) and a **phase-modulation** part (flutter-related, modulation depth ∝ 1/wavelength). Model as envelope-driven, AM/FM-modulated filtered noise.
- **Asperity noise:** from surface roughness / imperfect head contact — harsher, signal-correlated (u-he Satin exposes it separately with soft-gating).
- **Bias noise:** HF bias interacting with magnetic/physical variations (amplitude-modulation model — Ragle & Smaller, IEEE Trans. Magn.).
- **Hum:** mains 50/60 Hz + harmonics from electronics; add as tonal component.
- **Implementation:** filtered white noise (hiss); envelope-driven filtered noise (modulation/asperity); granular for dropouts/crackle. UAD ATR-102 exposes individually adjustable hiss, hum, wow, flutter, crosstalk.

### 10. Noise Reduction Systems & Their Artifacts

- **Dolby A** (pro, 4-band companding); **Dolby B/C/S** (consumer, sliding-band HF companding — B ≈10 dB @5 kHz, C ≈20 dB @5 kHz); **Dolby SR** (pro, multi-band, best); **Dolby HX Pro** (not companding — dynamic bias headroom extension); **dbx Type I/II** (broadband 2:1 companding, RMS detection + pre-emphasis).
- **Artifacts:** **breathing/pumping** (audible modulation of the noise floor with signal envelope — common with dbx), **mistracking** (encode/decode level or EQ mismatch → tonal error; especially audible with Dolby B/C on mass-duplicated tapes, or when azimuth/level/bias/remanence drift), spectral-skewing side effects. dbx gives greater dynamic-range extension but more obvious breathing; Dolby SR/S track best.
- To model: implement encode/decode companders; artifacts emerge naturally when encode/decode mismatch or levels are mis-set. u-he Satin's "Compander" recreates several Dolby/dbx systems and allows deliberately mismatched encode/decode.

### 11. Specific Machines, Tapes & Their Numbers

**Reel-to-reel & portable (weighted W&F, response, EQ):**
- **Studer A800** (1978, 24-track): W&F **0.06% @7.5, 0.04% @15, 0.04% @30 ips**; crystal-controlled speed ±0.2%. Real hardware often "almost unmeasurable." UAD emulation: speeds 7.5/15/30 ips; formulas 3M 250 / Ampex 456 / BASF 900 / Quantegy GP9; operating levels +3/+6/+7.5/+9.
- **Studer A80:** W&F 0.04% @15, 0.06% @7.5; response 30 Hz–18 kHz @15 ips; S/N 61 dB @15; CCIR/NAB.
- **Ampex ATR-102** (1976, mastering, ¼/½/1"): servo direct-drive capstan, **no pinch roller → very low flutter** (exact figure not confirmed in primary spec; commonly cited ≤~0.05%). NAB/CCIR/AES EQ (AES only at 30 ips). Optional transformer coloration. UAD adds ¼/½/1" head widths, tape delay, adjustable hiss/hum/wow/flutter/crosstalk.
- **Telefunken M15A:** W&F ±0.03% @15/30, ±0.05% @7.5 ips (IEC 386/DIN 45507); bias/erase 131 kHz; response 30 Hz–16 kHz ±1.5 dB @15 ips; S/N 64–69 dB; NAB/CCIR.
- **Otari MX-5050** (semi-pro ¼"): W&F <0.05% (NAB); 185/250/320 nWb/m switch; THD max 0.3% (15 ips, 250 nWb/m, 456); response 30 Hz–20 kHz ±2 dB @15 ips. *(Note: the original MX-80 is a distinct multitrack; its exact specs differ and were not confirmed here.)*
- **Revox B77 / PR99:** W&F <0.06% @15, <0.08% @7.5, <0.1% @3.75 ips; bias 120 kHz; response 30 Hz–22 kHz (+2/−3 dB) @15 ips; THD 0.5%. PR99 = balanced/calibrated B77.
- **Nagra IV-S** (portable): W&F 0.05% @15, 0.07% @7.5 ips (DIN); response 30 Hz–20 kHz ±2 dB @15; S/N 74.5 dB NAB @15; NAB/CCIR/NagraMaster EQ. *(HiFi Engine lists 0.028% @15 ips under a different weighting — treat as convention-dependent.)*
- **TASCAM Portastudio 424:** cassette 4-track, Type II high-bias + dbx; speeds 1.875 & 3.75 ips; response 40 Hz–16 kHz ±3 dB @3.75 ips; W&F <0.05% WRMS; S/N >90 dB (dbx). 244 (earlier): 40 Hz–14 kHz, W&F 0.06%, THD 1.5%.
- **Sony TC-D5 / WM-D6C Walkman Pro:** quartz-locked disc-drive capstan servo; Dolby B/C; metal-capable; excellent speed stability (exact W&F/response not confirmed in primary spec).
- **Sony Elcaset EL-7** (¼" tape in oversized shell @3.75 ips): W&F 0.04%; response 15 Hz–27 kHz (FeCr); S/N 67 dB (Dolby B); THD 0.8%.
- **Microcassette** (Olympus): 3.81 mm tape @2.4 or 1.2 cm/s; usable ~300 Hz–5 kHz (voice); EQ 200 µs (Type I) / 120 µs (Type IV); heavy wow/flutter.
- **8-track cartridge:** ¼" endless loop @3.75 ips; W&F ~0.25%; response ~30 Hz–16 kHz; S/N ~60 dB (Dolby).

**Reference fluxivity / operating levels:** 185 nWb/m (original Ampex/NAB, ~700 Hz; MRL uses 180/250 @1 kHz); 250 nWb/m (+3, US studio); 320 nWb/m (European/CCIR); 355 nWb/m (+6); 510 nWb/m (+9, EBU high-output). Tape classes: 456 = +6; GP9/499/SM900 = +9. **BASF/RMGI SM900 MOL = 14.0 dB @15 ips, 11.5 dB @7.5 ips** (highest RTM output). Ampex 456 reference 260 nWb/m; ~3% THD ≈ 762 nWb/m @1 kHz.

**Playback EQ time constants:** 15 ips NAB = 3180 + 50 µs; 15 ips IEC/CCIR = ∞ + 35 µs. 7.5 ips NAB = 3180 + 50 µs; IEC = 3180 + 70 µs. 30 ips = AES-1971/IEC2 only (no NAB standard existed). 3.75 ips NAB = 3180 + 90 µs. Cassette: Type I = 120 µs; Types II/III/IV = 70 µs. Corner conversion f = 1/(2πτ): 3180 µs = 50 Hz, 50 µs = 3183 Hz, 35 µs = 4547 Hz, 70 µs = 2274 Hz.

### 12. Plugin-Maker & Engineer Perspectives (subjective/practical)

- **Universal Audio** (Studer A800, Ampex ATR-102): emphasize **single-machine authenticity** — full electronic signal paths (Input/Sync/Repro), consultation with magnetic-recording expert Jay McKnight and Studer; A800 modeled from Allen Sides' Ocean Way unit. They add "beyond-hardware" controls (variable hiss/wow/flutter/crosstalk). Engineers report the A800 adds "low-end punch/glue," the ATR-102 is more "euphonic/mastering-grade" (Tape Op reported an inability to distinguish the A800 plugin from hardware once calibrated).
- **u-he Satin** (Urs Heckmann / Sascha Eversmeier): explicitly a **"tape effects construction kit,"** not a single-machine emulation — mix-and-match Rec/Repro EQ, tape speed/material, delay/flange modes, and a Dolby/dbx-style Compander. The **Satin manual is unusually technical** (service panel, response plots). Validated against a Studer A827.
- **Airwindows** (Chris Johnson): distinguishes **ToTape** (transparent, realistic "mixing to tape" — head bump, flutter, bias, "Dubly") from **Iron Oxide** (deliberately bandpassy "slam"/effect for single tracks). Johnson prizes realism over "smear," and iterated flutter toward "physical tape" behavior; ToTape7/9 add clipping and HF "soak."
- **Others:** Waves (Abbey Road J37, Kramer Master Tape), Softube Tape, Slate VTM, Acustica (Nebula — dynamic convolution / Volterra kernels), IK T-RackS Tape Machines, Baby Audio TAIP, Wavesfactory Cassette, AudioThing Reels, PSP Vintage Warmer, Klanghelm, ToneBoosters (ReelBus).
- **What engineers say tape does:** glue/cohesion, transient softening, low-end bloom (head bump), gentle HF rolloff, added low-order harmonics, subtle compression. **Where emulations fall short:** the subtle non-repeating electrical/mechanical noises, dropouts, and wear — Chowdhury identified precisely this as the biggest gap: *"The largest difference between the model and the physical machine is the subtle electrical and mechanical noises and dropouts present in the physical machine, presumably caused by the age and wear-and-tear of the machine, which we did not attempt to characterize in our model."*

### 13. DSP Implementation Concerns

- **Antialiasing the nonlinearity:** brute-force oversampling (16–32×) OR **ADAA**. ADAA (Parker, Zavalishin & Le Bivic DAFx-16; Bilbao, Esqueda, Parker & Välimäki, IEEE SP Letters 24(7), 2017 for memoryless; **Holters, DAFx-19, for stateful systems** like hysteresis; Albertini, Bernardini & Sarti DAFx-20 for WDF) approximates upsample-distort-downsample using antiderivatives of the nonlinearity. Caveats: 1st-order ADAA adds a half-sample delay; 2nd-order needs divide-by-zero fallbacks; ADAA imposes a mild LF/lowpass side effect. Best practice: **combine low-order ADAA with modest (2×) oversampling.** Chowdhury's open ADAA repo compares algorithms at 2×/4×/8×.
- **coth/tanh optimization:** Lambert continued fraction (§3).
- **Delay line:** integer buffer + fractional interpolator (Thiran allpass or 3rd-order Lagrange); smooth modulation and manage allpass transients.
- **Parameter smoothing:** smooth all user params (speed, bias, flutter depth, loss) to avoid zipper noise; speed changes must retune loss FIRs and delay length.

### 14. Flexible Parameter Design

**Physically-meaningful internal set** (the "north star"):
- **Tape:** Ms, a, α, k (≈Hc), c; coating thickness δ; coercivity/formulation.
- **Heads:** record gap g_r, play gap g_p, head width W, turns N, efficiency E, head-tape spacing d.
- **Transport:** tape speed v; wow amplitude/rate; flutter depth/spectrum; scrape-flutter level.
- **Bias:** frequency f_bias, amplitude B (over/under-bias).
- **Noise:** hiss level/spectrum, modulation-noise depth, asperity level, hum level, dropout rate.
- **EQ:** record EQ, playback EQ (NAB/IEC/AES time constants).

**Exposed (user-facing) macros** mapping onto physics:
- **Input/Drive** → record level into hysteresis.
- **Bias** → B (remapped for the tone/distortion tradeoff).
- **Tape Speed** → v (retunes loss FIR + head bump + flutter).
- **Tape Type** → Ms/Hc/MOL preset.
- **Wow / Flutter** → delay-modulation depth & spectrum.
- **Age/Wear** (macro) → scales spacing loss + flutter + modulation noise + dropouts + azimuth HF loss together.
- **Head Bump**, **Noise/Hiss**, **Output.**

This lets one architecture span **pristine 30 ips half-inch Studer → trashed microcassette dictaphone** by moving these along their physical ranges.

### 15. Measurement & Validation Methodology

- **Sine sweeps** (record→playback) for frequency response (reveals head bump, HF loss, gap null, speed dependence).
- **MRL / alignment tapes** (Magnetic Reference Laboratory) for reproduce-level, EQ, and azimuth calibration at a reference fluxivity (e.g. 250 nWb/m).
- **THD-vs-level curves** to extract MOL (3% 3rd-harmonic) and SOL (10 kHz).
- **Flutter:** 3.15/3 kHz tone with DIN/NAB weighting; or the **pulse-train method** (Chowdhury/Arnardottir) to recover the delay trajectory directly.
- **Noise floor:** erased-tape spectrum (hiss) and signal-present spectrum (modulation/asperity) at multiple levels.
- **Validating the emulation:** null tests against captured hardware output where possible; compare THD/harmonic profiles, per-speed frequency response, flutter spectra, and noise spectra. Neural-modelling papers (Aalto) use objective error metrics; UAD uses A/B against the physical machine.

---

## Recommendations

**Stage 1 — Build the physics backbone (JUCE/C++):**
1. Implement the record head (zero-D Karlqvist → H = N·E·I/g), the **Jiles-Atherton ODE via RK4 (or trapezoidal + Newton-Raphson) at 16× oversampling**, and play-head differentiation + loss FIR (spacing/thickness/gap) exactly as in Chowdhury's DAFx-19 / CHOWTapeModel. Validate against his open-source repo. *Benchmarks:* hysteresis loop matches; "deadzone" appears as bias→0; head bump + HF loss move correctly with speed.
2. Add the modulating fractional-delay line (start with 3rd-order Lagrange; upgrade to Thiran allpass if LF phase matters) for wow/flutter.

**Stage 2 — Optimize & antialias:**
3. Replace brute-force 16–32× with **1st/2nd-order stateful ADAA (Holters) + 2× oversampling**; measure aliasing (target ≤ −72 dB) and CPU. *Threshold to change approach:* if ADAA LF droop or coefficient-change transients become audible, revert to higher oversampling.

**Stage 3 — Character & flexibility:**
4. Add bias (over/under), speed-dependent loss + head bump, and the noise suite (hiss + signal-dependent modulation/asperity noise + hum + dropouts).
5. Add an optional Dolby/dbx compander with intentional mistracking for artifacts.
6. Build the **macro layer** (Input, Bias, Speed, Tape Type, Wow/Flutter, Age/Wear, Head Bump, Output) over the physical parameters; ship presets from the machine table (§11) spanning Studer 30 ips → microcassette.

**Per-target validation gate:** before declaring a preset "done," match (a) per-speed frequency response incl. head bump, (b) THD-vs-level (MOL/SOL), (c) flutter spectrum/percentage, (d) noise spectrum.

**When to prefer neural over physical:** to capture a *specific* worn machine's idiosyncrasies from recordings where interpretability isn't required, use RNN + diffusion (Aalto DAFx-23); otherwise the physical model is more flexible and controllable.

---

## Caveats & Source-Quality Notes

- **(a) Established physics/engineering** — Karlqvist field, Wallace spacing loss, gap/thickness loss, EQ time constants, hysteresis physics, machine specs — is well grounded (Bertram, *Theory of Magnetic Recording*; Mallinson, *Foundations of Magnetic Recording*; Jorgensen, *Complete Handbook of Magnetic Recording*; Camras, *Magnetic Recording Handbook*; Daniel, *Magnetic Recording: The First 100 Years*; manufacturer manuals; AES standards).
- **(b) DSP modelling techniques** — J-A discretization, oversampling factors, ADAA, fractional delay, chain ordering — come from peer-reviewed DAFx/IEEE/JAES work (Chowdhury DAFx-19; Holters DAFx-19; Bilbao/Parker/Esqueda/Välimäki; Laakso/Välimäki/Karjalainen/Laine; Mikkonen et al. DAFx-23). Chowdhury's J-A tape parameters are literature-derived for ferric oxide and **approximate** — real tapes vary.
- **(c) Subjective/practical claims** from plugin makers (UAD "meticulous," Satin "toolkit," Airwindows realism) and engineers (glue, bloom, transient softening) are marketing/experiential, not measured — treat accordingly.
- **Numeric flags:** Ampex ATR-102 and Sony WM-D6C/TC-D5 exact wow/flutter figures were **not** confirmed against primary spec sheets. Nagra IV-S W&F is quoted as both 0.05% (DIN) and 0.028% (different weighting). Many published W&F numbers are **spec maxima** — well-maintained machines measure lower, worn ones higher. The **Otari MX-80** is a distinct multitrack from the MX-5050 cited here. **3M 250** MOL in nWb/m was not located. Forum sources (Tapeheads, Gearspace) are hobbyist-reliable and corroborative but not primary.
- **Model scope:** the zero-dimensional Chowdhury model omits self-demagnetization and full 2-D/depth spatial magnetization; he notes full spatial modelling would be *"1600× more computationally complex"* (16× oversampling × 100 spatial samples). This is a deliberate accuracy/cost tradeoff — acceptable for a real-time plugin, but the reason no physical model perfectly captures short-wavelength/depth behavior.

---

### Primary literature & code (go read these)
- **Chowdhury, J.** *"Real-Time Physical Modelling for Analog Tape Machines,"* DAFx-19, pp. 292–298. PDF: dafx.de/paper-archive/2019/DAFx2019_paper_3.pdf and ccrma.stanford.edu/~jatin/420/tape/TapeModel_DAFx.pdf
- **CHOWTapeModel / AnalogTapeModel** repo: github.com/jatinchowdhury18/AnalogTapeModel ; **ADAA** repo: github.com/jatinchowdhury18/ADAA
- **Chowdhury Medium**, *"Complex Nonlinearities Ep. 3: Hysteresis"* (RK/ADAA/coth optimization walkthrough).
- **Jiles, D.C. & Atherton, D.L.** *"Theory of Ferromagnetic Hysteresis,"* J. Magn. Magn. Mater. 61(1–2):48–60, 1986 (doi:10.1016/0304-8853(86)90066-1); **Jiles, Thoelke & Devine,** IEEE Trans. Magn. 28(1):27–35, 1992 (parameter determination).
- **Holters, M.** *"Antiderivative Antialiasing for Stateful Systems,"* DAFx-19; **Bilbao, Esqueda, Parker, Välimäki,** *"Antiderivative Antialiasing for Memoryless Nonlinearities,"* IEEE SP Letters 24(7), 2017.
- **Laakso, Välimäki, Karjalainen, Laine,** *"Splitting the Unit Delay,"* IEEE SP Mag 13(1):30–60, 1996; Smith, CCRMA fractional-delay notes (ccrma.stanford.edu/~jos/Interpolation/).
- **Mikkonen, Wright, Moliner, Välimäki,** *"Neural Modeling of Magnetic Tape Recorders,"* DAFx-23 (arXiv:2305.16862); **Kaloinen,** Aalto MSc 2022 (tape echo).
- **Daniel, E.D.** *"Tape Noise in Audio Recording,"* JAES 20(2):92–99, 1972 (AES e-lib id 2095).
- **Tannous, C.** *"The Karlqvist approximation revisited,"* arXiv:1504.07625; **Bertram,** *Theory of Magnetic Recording,* Cambridge, 1994.
- **Mörée & Leijon,** *"Review of Hysteresis Models for Magnetic Materials,"* Energies 16(9):3908, 2023 (J-A vs Preisach vs Coleman-Hodgdon vs Duhem).
- **u-he Satin user guide** (u-he.com/downloads/manuals/plugins/satin) — unusually technical, with service panel and response plots.
- **UAD** Studer A800 / Ampex ATR-102 product & manual pages (uaudio.com; help.uaudio.com).
- **Airwindows** ToTape/Iron Oxide pages and commentary (airwindows.com).
- **Wow & flutter standards** overview: en.wikipedia.org/wiki/Wow_and_flutter_measurement (DIN 45507/IEC 386/NAB/JIS/CCIR/AES6).