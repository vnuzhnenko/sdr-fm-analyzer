# Symbol Synchronizer (Clock Recovery) in FM RDS/RBDS

This document explains the theory, mathematics, and software architecture of **Symbol Timing Recovery (Symbol Synchronization)** in an SDR FM RDS receiver. It details why a receiver cannot simply slice incoming baseband samples at fixed intervals, how **Timing Error Detectors (TEDs)** such as **Gardner** and **Mueller–Müller** lock onto the transmitter's symbol clock, and how $2,375\text{ Hz}$ Manchester half-bits ("chips") are aligned into clean $1,187.5\text{ baud}$ RDS data bits.

---

## Glossary

| Term | Expansion | Meaning in This Pipeline |
| :--- | :--- | :--- |
| **PI Loop Filter** | **Proportional–Integral Loop Filter** *(pronounced "P-I", not $\pi$)* | A two-part feedback controller inside a PLL (a PID controller without the noise-amplifying Derivative term). **Proportional (`kp * e`)** reacts immediately to fix current phase error; **Integral (`ki * e`)** accumulates error over time to track steady clock-rate/frequency drift; **Loop Filter** smooths out noisy sample-to-sample jitter. |
| **TED** | **Timing Error Detector** | An algorithm (such as Gardner or Mueller–Müller) that inspects analog sample amplitudes to measure whether the receiver's symbol clock is running early ($e > 0$), late ($e < 0$), or on-time ($e = 0$). |
| **PLL** | **Phase-Locked Loop** | A closed feedback loop that continuously adjusts an internal oscillator or clock until its phase and frequency match an incoming reference signal. |
| **Symbol** | **Modulated Waveform Unit** | A single discrete waveform state transmitted during one baud interval to carry digital data (1 bit in BPSK, 2 bits in QPSK, etc.). In FM RDS, one symbol lasts $T_b \approx 842.1\ \mu\text{s}$ ($1,187.5\text{ baud}$, $\approx 210.5$ samples at $250\text{ kSPS}$) and consists of two opposite-polarity Manchester **chips** (`[+1, -1]` or `[-1, +1]`). |
| **Chip** | **Manchester Half-Bit** | One half of a Manchester-encoded RDS symbol. Because each $1,187.5\text{ baud}$ bit splits into two opposite-polarity halves, the chip rate is $2,375\text{ Hz}$. |
| **Group Delay** | **Filter Phase Delay ($\tau_g$)** | The time lag introduced by causal TX/RX filters as a signal passes through them, shifting pulse peaks relative to nominal bit boundaries. |
| **In-Band Noise** | **Noise within $0\text{–}2.8\text{ kHz}$** | Noise that shares the same frequency band as the baseband RDS pulses. Unlike out-of-band noise ($>2.8\text{ kHz}$) and the $114\text{ kHz}$ Costas ripple, in-band noise passes straight through the LPF and causes wobbles near zero crossings on weak stations. |


---

## 1. The Problem: Finding Symbol Centers in a Noisy, Analog Stream

After the [Costas Loop](./fm-rds-costas-loop.md) and baseband low-pass filter strip away the $57\text{ kHz}$ carrier and $114\text{ kHz}$ double-frequency ripple, the receiver holds a smooth, continuous analog waveform sampled at **$f_s = 250\text{ kSPS}$**.

To extract digital bits, the receiver must determine the **exact instant** to sample each Manchester half-bit ("chip") at $f_{\text{chip}} = 2 \times 1,187.5 = \mathbf{2,375\text{ Hz}}$ (or each full bit at $1,187.5\text{ baud}$). Four physical realities make this non-trivial:

1. **Fractional Samples per Symbol:**
   $$\text{Samples per chip} = \frac{250,000}{2,375} \approx \mathbf{105.263157\dots}$$
   $$\text{Samples per bit} = \frac{250,000}{1,187.5} \approx \mathbf{210.526315\dots}$$
   Because a symbol does not span an integer number of samples, taking fixed integer chunks (e.g. every 105 samples) accumulates a $0.263$-sample error every chip—drifting completely off the symbol peak within ~200 chips.
2. **Unknown Initial Phase & Filter Group Delay:**
   When a buffer arrives from the SDR, a symbol may start at any sample index. Furthermore, the TX pulse-shaping filter and RX low-pass filter introduce unknown group delay, shifting the true symbol peaks relative to nominal bit boundaries.
3. **Independent Crystal Oscillators (Clock Drift):**
   The FM station and a HackRF run on separate quartz crystals. Even a tiny $10\text{–}50\text{ ppm}$ frequency mismatch causes an open-loop clock counter to slowly drift out of phase and sample on top of transition edges instead of pulse peaks.
4. **Why Naive Zero-Crossing Fails in Noise:**
   Real RF pulses are band-limited (rounded hills, not sharp square waves) and corrupted by Gaussian noise. A simple sign-flip detector (`prev * curr < 0`) suffers from **noise chatter**—bouncing across zero multiple times at each transition—and gives a tiny noise ripple the exact same weight as a strong symbol transition.

> [!IMPORTANT]
> **What We Need:** A closed-loop **Timing Error Detector (TED)** that inspects the *analog amplitude* of the smooth baseband waveform and outputs a noise-tolerant steering signal $e[n]$:
> * $e[n] > 0 \implies$ Sampled **too early** (slow the clock down / sample later).
> * $e[n] < 0 \implies$ Sampled **too late** (speed the clock up / sample earlier).
> * $e[n] = 0 \implies$ Locked **dead-center** on the symbol peak.

---

## 2. The Solution: Closed-Loop Timing Recovery (Timing PLL)

Architecturally, a Symbol Synchronizer is a **Phase-Locked Loop (PLL) for time**—mirroring the Costas Loop's structure:
* **Costas Loop:** Tracks **carrier phase & frequency** ($57\text{ kHz}$) using `sign(I) * Q` and a **Proportional–Integral (PI) loop filter**.
* **Symbol Synchronizer:** Tracks **symbol clock phase & rate** ($2,375\text{ Hz}$ chips) using a **TED** (e.g. Gardner) and a **Proportional–Integral (PI) loop filter**.

```mermaid
flowchart TD
    In["Smooth Baseband x[n] (250 kSPS, post-Costas LPF)"]

    In --> Acc["Fractional Clock Accumulator\n(clock_phase += clock_step)"]

    Acc --> MidCheck{"clock_phase crossed 0.5?"}
    MidCheck -- YES --> SaveMid["Capture Midpoint Sample\nmid_sample = x[n]"]

    Acc --> PeakCheck{"clock_phase >= 1.0?"}
    PeakCheck -- YES --> SavePeak["Capture Symbol Peak\ncurr_peak = x[n]\nclock_phase -= 1.0"]

    SaveMid --> TED["Timing Error Detector (Gardner)\ne = mid_sample × (prev_peak - curr_peak)"]
    SavePeak --> TED

    TED --> LoopFilter["PI Timing Loop Filter\nclock_phase -= kp × e\nclock_step  -= ki × e"]
    LoopFilter -. "Adjusts Clock Phase & Rate" .-> Acc

    SavePeak --> PairSync["Manchester Chip-Pair Alignment\n(Detect bit boundaries & slice 2 chips → 1 bit)"]
    PairSync --> DiffDec["Differential Decoder\nd[n] = e[n] ^ e[n-1]"]
    DiffDec --> Out["Clean RDS Bitstream (1,187.5 baud) → CRC Sync"]

    style TED fill:#f96,stroke:#333,stroke-width:2px
    style Out fill:#6cf,stroke:#333,stroke-width:2px
```

---

## 3. Timing Error Detector (TED) Algorithms

> [!NOTE]
> **Indexing Convention (`x[n]`, `x[n - 1/2]`, `x[n - 1]`):**
> In the TED equations below, `n` denotes the **chip index**, where consecutive indices are separated by one full chip period ($\approx 105.26$ samples at $250\text{ kSPS}$). Between chip boundaries, incoming samples simply advance the fractional clock (`clock_phase += clock_step`), while the detector captures targeted snapshots at half-chip and full-chip crossings:
>
> ```text
> Buffer Sample:   #0                  #53                  #105
> clock_phase:    0.0                  0.5                  1.0
>                  │                    │                    │
>                  ▼                    ▼                    ▼
>             x[n - 1]             x[n - 1/2]              x[n]
>           (prev_peak)           (mid_sample)          (curr_peak)
>
> Intermediate samples (#1..#52 and #54..#104) only advance `clock_phase += clock_step`.
> ```
>
> * **Gardner** captures both the half-chip midpoint (`#53`, `mid_sample`) and the chip peak (`#105`, `curr_peak`), evaluating them alongside the previous peak (`#0`, `prev_peak`).
> * **Mueller–Müller** evaluates only the full-chip peaks (`#0` and `#105`).

### A. The Gardner Algorithm (1986) — *Recommended for RDS*

Gardner uses **2 samples per chip**: the chip peak $x[n]$ (at `clock_phase = 1.0`) and the midpoint between adjacent chips $x[n - \tfrac{1}{2}]$ (at `clock_phase = 0.5`):

$$e[n] = x\left[n - \tfrac{1}{2}\right] \cdot \Big(x[n - 1] - x[n]\Big)$$

#### How It Works
Consider a falling transition from **$+1$ to $-1$** (so the slope term $x[n-1] - x[n] \approx +2$):

```text
  +1 │  ● x[n-1]
     │    \
   0 │─────●─────────  <-- Ideal midpoint (zero-crossing)
     │      \
  -1 │       ● x[n]
```

* **On-Time:** The midpoint lands right on $0 \implies e[n] = 0$.
* **Too Early:** The midpoint lands slightly *before* zero (still positive, $> 0$) $\implies e[n] > 0$ (*slow the clock down*).
* **Too Late:** The midpoint lands slightly *after* zero (already negative, $< 0$) $\implies e[n] < 0$ (*speed the clock up*).
* **Rising Transition ($-1 \to +1$):** Both $x[n - \tfrac{1}{2}]$ and $(x[n-1] - x[n])$ invert sign, so their product keeps the **exact same steering sign**.
* **No Transition ($+1 \to +1$ or $-1 \to -1$):** $(x[n-1] - x[n]) \approx 0 \implies e[n] \approx 0$, so consecutive identical chips do not inject jitter.

**Key Strength:** Gardner is **non-data-aided**—it multiplies analog amplitudes directly without needing hard bit decisions, making it highly resilient to Gaussian noise.

---

### B. The Mueller–Müller (M&M) Algorithm (1976)

Mueller–Müller requires only **1 sample per symbol** (no midpoint sample), trading the extra sample for hard bit decisions $a[n] = \text{sign}(x[n])$:

$$e[n] = a[n - 1] \cdot x[n] - a[n] \cdot x[n - 1]$$

On a $+1 \to -1$ transition ($a[n-1] = +1,\ a[n] = -1$), this simplifies to $e[n] = x[n] + x[n-1]$:
* **On-Time:** Symmetric peaks ($+1.0$ and $-1.0$) $\implies e[n] = 0$.
* **Too Early:** $x[n-1] \approx +0.9$ and $x[n] \approx -0.7$ (pulled up by previous pulse tail) $\implies e[n] = +0.2 > 0$.
* **Too Late:** $x[n-1] \approx +0.7$ and $x[n] \approx -0.9$ $\implies e[n] = -0.2 < 0$.

**Tradeoff:** Lower computational cost (1 sample/symbol), but **decision-directed**—it requires carrier lock first and is slightly more sensitive to decision errors at low SNR.

---

### Comparison of TED Techniques

| Property | Simple Zero-Crossing | Gardner TED | Mueller–Müller (M&M) TED |
| :--- | :--- | :--- | :--- |
| **Samples per Chip** | Continuous (high rate) | **2 samples / chip** | **1 sample / chip** |
| **Noise Immunity** | Low (false sign flips) | **High** | Medium–High |
| **Needs Bit Decisions?** | No | **No** (Non-data-aided) | Yes ($a[n] = \text{sign}(x[n])$) |
| **Needs Carrier Lock First?** | Yes | **No** (also works on complex I/Q) | Yes |
| **Typical SDR Role** | Basic prototypes | **Gold standard for RDS / BPSK** | Ultra-low-CPU pipelines |

---

## 4. Aligning Chips ($2,375\text{ Hz}$) into Manchester Bits ($1,187.5\text{ baud}$)

Running the Gardner loop at the **chip rate** ($2,375\text{ Hz}$) produces a stream of clean, peak-aligned chip values (`+1` or `-1`), two per RDS bit. However, we still need to know **which pair of chips forms a bit**:

```text
Correct Grouping (Bit-Aligned):
[ +1, -1 ]  [ -1, +1 ]  [ +1, -1 ]  [ +1, -1 ]
   Bit 1       Bit 0       Bit 1       Bit 1

Wrong Grouping (Shifted by 1 Chip):
  +1,  [ -1, -1 ]  [ +1, +1 ]  [ -1, +1 ] ...
        ▲ INVALID!  ▲ INVALID!
```

Because Manchester (G.E. Thomas) mandates that **every valid bit consists of two opposite-polarity halves** (`[+1, -1]` for `1`, `[-1, +1]` for `0`):
* Two identical consecutive chips (`+1, +1` or `-1, -1`) are **impossible inside a single bit**—they can *only* occur across a **bit boundary** (between `1` and `0`, or `0` and `1`).
* Whenever the pair aligner detects `chip_0 * chip_1 > 0` (same sign), it immediately knows it straddled a boundary and shifts its 2-chip framing by 1 chip.
* Once aligned, each valid pair `[chip_0, chip_1]` is sliced directly into a bi-phase symbol:
  $$e_n = (\text{chip}_0 > \text{chip}_1)\ ?\ 1 : 0$$
  and passed to the [Differential Manchester Decoder](./fm-rds-manchester-decoding.md) (`d[n] = e[n] ^ e[n-1]`).

---

## 5. Constellation Intuition: Before vs. After Symbol Sync

When visualizing a BPSK signal in the `(I, Q)` constellation plane:
* **Before Symbol Synchronization (full $250\text{ kSPS}$ rate):** Locked Costas samples form a **solid horizontal line** from `-1` to `+1` because intermediate samples are plotted while the waveform is *in transit* between peaks.
* **After Symbol Synchronization (1 peak sample per chip):** All transition samples vanish, collapsing the constellation into **two tight BPSK dot-clouds** centered at `(-1, 0)` and `(+1, 0)`.

---

## 6. Related Documentation & Visual Simulations

* **Previous Stage:** [docs/costas-loop.md](./fm-rds-costas-loop.md) — $57\text{ kHz}$ carrier recovery and I/Q downconversion.
* **Next Stage:** [docs/fm-rds-manchester-decoding.md](./fm-rds-manchester-decoding.md) — Differential Manchester decoding ($d_n = e_n \oplus e_{n-1}$).
* **System Overview:** [docs/fm-rds-metadata.md](./fm-rds-metadata.md) — Full RDS pipeline and 104-bit group framing.
