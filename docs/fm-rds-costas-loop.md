# The Costas Loop: Carrier Recovery and BPSK Demodulation

This document explains the theory, mathematics, architecture, and software implementation of the **Costas Loop** (invented by John P. Costas in 1956). It details why conventional Phase-Locked Loops (PLLs) fail on suppressed-carrier digital signals (such as RDS/RBDS at $57\text{ kHz}$) and how the Costas loop simultaneously recovers both the **coherent carrier (phase and frequency)** and the **demodulated baseband bitstream**.

---

## 1. The Core Problem: Suppressed-Carrier Signals

In digital communications, Binary Phase Shift Keying (**BPSK**) modulates binary data $m(t) \in \{+1, -1\}$ directly onto a sinusoidal subcarrier:

$$s(t) = m(t) \cdot \cos(\omega_c t + \theta)$$

Where:
* $\omega_c = 2\pi f_c$ is the nominal subcarrier frequency (e.g., $f_c = 57\text{ kHz}$ for RDS).
* $m(t)$ is the bipolar digital symbol stream jumping between $+1$ (bit `1`) and $-1$ (bit `0`).
* $\theta$ is an unknown channel phase offset.

### Why Standard PLLs Fail

A standard analog or digital Phase-Locked Loop (PLL) tracks an incoming signal by multiplying it with a local oscillator and filtering the product to measure phase error. This works well for continuous tones like the $19\text{ kHz}$ stereo pilot.

However, on a BPSK or DSB-SC signal, a conventional PLL fails for two critical reasons:

1. **Suppressed Carrier (Zero Mean):**
   Because digital data has roughly equal numbers of 0s and 1s, the statistical expectation of the data stream is zero:
   $$\mathbb{E}[m(t)] = 0$$
   Consequently, there is no discrete spectral spike (carrier wave) at $57\text{ kHz}$ in the frequency spectrum. The carrier energy is completely distributed into the modulation sidebands ($54.6\text{ kHz to } 59.4\text{ kHz}$). There is no constant tone for a simple PLL to latch onto.
2. **$180^\circ$ Phase Inversions:**
   Every time the data bit transitions between $+1$ and $-1$, the carrier phase jumps instantaneously by $180^\circ$ ($\pi$ radians):
   $$-1 \cdot \cos(\omega_c t + \theta) = \cos(\omega_c t + \theta + \pi)$$
   A standard PLL treats this sudden 180° flip as a large phase error and tries to shift its oscillator rapidly to fix it, causing the loop to lose lock.

---

## 2. Costas's Insight: Multiplying In-Phase and Quadrature

In 1956, John P. Costas recognized that by splitting the receiver into two quadrature paths—**In-Phase ($I$)** and **Quadrature ($Q$)**—and multiplying their filtered outputs together, the unknown data symbol $m(t)$ can be eliminated mathematically.

### Mathematical Derivation

Suppose the received signal is:
$$x(t) = m(t) \cdot \cos(\omega_c t + \theta)$$

The receiver generates a local estimate with a Numerically Controlled Oscillator (NCO) running at phase $\hat{\theta}$:
$$\text{Local Carrier } I = 2\cos(\omega_c t + \hat{\theta})$$
$$\text{Local Carrier } Q = -2\sin(\omega_c t + \hat{\theta})$$

Let $\Delta \theta = \theta - \hat{\theta}$ represent the phase error between the transmitter's carrier and our local oscillator.

#### Step 1: Downconversion (Mixing)
Multiplying $x(t)$ with the local quadrature carriers yields:

$$\begin{aligned}
I_{\text{raw}}(t) &= x(t) \cdot 2\cos(\omega_c t + \hat{\theta}) \\
&= 2 m(t) \cos(\omega_c t + \theta) \cos(\omega_c t + \hat{\theta}) \\
&= m(t) \Big[ \cos(\Delta \theta) + \cos(2\omega_c t + \theta + \hat{\theta}) \Big]
\end{aligned}$$

$$\begin{aligned}
Q_{\text{raw}}(t) &= x(t) \cdot \big(-2\sin(\omega_c t + \hat{\theta})\big) \\
&= -2 m(t) \cos(\omega_c t + \theta) \sin(\omega_c t + \hat{\theta}) \\
&= m(t) \Big[ \sin(\Delta \theta) - \sin(2\omega_c t + \theta + \hat{\theta}) \Big]
\end{aligned}$$

#### Step 2: Arm Filtering (Low-Pass Filter)
Low-pass filtering removes the high-frequency double-carrier terms ($2\omega_c \approx 114\text{ kHz}$):

$$I(t) = m(t) \cdot \cos(\Delta \theta)$$
$$Q(t) = m(t) \cdot \sin(\Delta \theta)$$

#### Step 3: Phase Error Detector
Now, multiply $I(t)$ and $Q(t)$ together:

$$\begin{aligned}
e(t) &= I(t) \times Q(t) \\
&= \big[ m(t) \cos(\Delta \theta) \big] \cdot \big[ m(t) \sin(\Delta \theta) \big] \\
&= m^2(t) \cdot \sin(\Delta \theta) \cos(\Delta \theta)
\end{aligned}$$

Because $m(t)$ is always either $+1$ or $-1$:
$$m^2(t) = (+1)^2 = (-1)^2 = \mathbf{+1}$$

Using the double-angle identity $\sin(\Delta \theta)\cos(\Delta \theta) = \frac{1}{2}\sin(2\Delta \theta)$:

$$e(t) = \frac{1}{2}\sin(2\Delta \theta) \approx \Delta \theta \quad (\text{for small } \Delta \theta)$$

> [!NOTE]
> **The data modulation $m(t)$ has vanished.**
> The error signal $e(t)$ depends strictly on the phase offset $\Delta \theta$. It is completely immune to whether the transmitted data bit was a `0` or a `1`.

### Intuition: Why $180^\circ$ Bit Flips Do Not Disturb the NCO

A common question is: *"If the incoming signal flips phase by $180^\circ$ on every bit change, why doesn't the NCO get thrown off?"*

The answer is that **the NCO never tries to follow the $180^\circ$ bit flips**, because the phase detector is completely blind to them. Even an instantaneous bit flip in a single sample leaves the error signal unchanged.

#### Numeric Example ($\Delta \theta = +5^\circ$)
Suppose the NCO is closely locked to $57\text{ kHz}$ with a small residual phase error of $\Delta\theta = +5^\circ$:

* **Bit is `+1` (no flip):**
  * $I = (+1)\cos(5^\circ) = \mathbf{+0.996}$
  * $Q = (+1)\sin(5^\circ) = \mathbf{+0.087}$
  * Error: $e = \text{sign}(I) \times Q = (+1) \times (+0.087) = \mathbf{+0.087}$
* **Next sample, bit instantly flips to `-1` ($180^\circ$ phase jump):**
  * **Both** $I$ and $Q$ negate at the exact same instant:
  * $I = (-1)\cos(5^\circ) = \mathbf{-0.996}$
  * $Q = (-1)\sin(5^\circ) = \mathbf{-0.087}$
  * Error: $e = \text{sign}(I) \times Q = (-1) \times (-0.087) = \mathbf{+0.087}$ *(identical!)*

Because a $180^\circ$ flip negates **both** arms simultaneously, the two minus signs cancel out: $(-) \times (-) = (+)$.
* A **standard PLL** only looks at $Q$, which suddenly jumps from $+0.087$ to $-0.087$, jerking the oscillator back and forth until it loses lock.
* A **Costas Loop** sees the exact same $+0.087$ error before and after the flip. From the NCO's perspective, the bit flip never happened—it keeps spinning smoothly at $57\text{ kHz}$, tracking only slow crystal drift while the $\pm 1$ data passes cleanly out of the $I$ arm.

---

## 3. Costas Loop end-to-end graphical intuition

![Costas loop](./images/costas_loop_e2e.png)

---

## 3. Architecture & Block Diagram

```mermaid
flowchart TD
    In["Bandpass Filtered Input x[n] (57 kHz)"]

    In --> MixI["In-Phase Mixer (×)"]
    In --> MixQ["Quadrature Mixer (×)"]

    MixI --> LPF_I["In-Phase Arm LPF"]
    MixQ --> LPF_Q["Quadrature Arm LPF"]

    LPF_I --> I_out["I[n]: Recovered Baseband Data m(t)"]
    LPF_Q --> Q_out["Q[n]: Quadrature Phase Error"]

    I_out --> PhaseDet["Phase Error Detector: e = sign(I) × Q"]
    Q_out --> PhaseDet

    PhaseDet --> LoopFilter["PI Loop Filter (Proportional-Integral)"]
    LoopFilter --> NCO["NCO / Oscillator: Phase Accumulator (θ)"]

    NCO -. "cos(θ)" .-> MixI
    NCO -. "-sin(θ)" .-> MixQ

    style I_out fill:#6cf,stroke:#333,stroke-width:2px
    style PhaseDet fill:#f96,stroke:#333,stroke-width:2px
    style NCO fill:#9cf,stroke:#333,stroke-width:2px
```

When the loop locks ($\Delta \theta \to 0$):
* $\cos(\Delta \theta) \to 1 \implies \mathbf{I(t) = m(t)}$: The **In-phase arm output is directly the recovered original baseband data**.
* $\sin(\Delta \theta) \to 0 \implies \mathbf{Q(t) = 0}$: The Quadrature arm contains only residual noise.
* $e(t) \to 0$: The NCO is locked in frequency and phase to the broadcast subcarrier.

---

## 4. Phase Detector Variants

While the classical multiplier $e = I \times Q$ works well in theory, real-world signals have varying signal strength. Modern SDR implementations often use modified phase detectors:

| Type | Equation | Advantages / Characteristics |
| :--- | :--- | :--- |
| **Standard Costas** | $e[n] = I[n] \cdot Q[n]$ | Pure mathematical multiplier. Gain depends on signal power ($A^2$). |
| **Decision-Directed (Hard Limiting)** | $e[n] = \text{sign}(I[n]) \cdot Q[n]$ | **Recommended.** Gain is independent of signal amplitude; broader lock range and lower computational cost. |
| **Normalized / ArcTangent** | $e[n] = \text{atan2}(Q[n], I[n])$ | Widest linear capture range $[-\pi/2, +\pi/2]$, but requires transcendental function evaluation. |

---

## 5. Loop Filter Design (Proportional-Integral Control)

The error signal $e[n]$ drives a discrete 2nd-order **Proportional-Integral (PI)** loop filter:
* **Proportional Branch ($\alpha \cdot e$):** Corrects immediate phase jitter.
* **Integral Branch ($\beta \cdot \sum e$):** Accumulates and cancels steady-state frequency offsets (e.g., oscillator drift between HackRF and the radio station).

### Loop Parameter Calculation

For a chosen loop bandwidth $B_L$ (typically $20\text{–}100\text{ Hz}$) and damping factor $\zeta \approx 0.707$ (critically damped for zero oscillation overshoot):

$$\theta_n = \frac{4 \zeta B_L}{f_s \cdot (\zeta + \frac{1}{4\zeta})}$$

$$\alpha = \frac{4 \zeta \theta_n}{1 + 2\zeta \theta_n + \theta_n^2}$$

$$\beta = \frac{4 \theta_n^2}{1 + 2\zeta \theta_n + \theta_n^2}$$

* For $f_s = 250\text{ kSPS}$ and $B_L \approx 30\text{ Hz}$, typical gains are $\alpha \approx 0.001\text{–}0.01$ and $\beta \approx \alpha^2 / 4$.

---

## 6. The $180^\circ$ Ambiguity & RDS Immunity

Notice that in the error detector:
$$e(t) = \frac{1}{2} \sin(2 \Delta \theta)$$

The detector produces zero error ($e(t) = 0$) at two stable equilibrium points:
1. $\Delta \theta = 0^\circ \implies I(t) = +m(t)$ (True polarity)
2. $\Delta \theta = 180^\circ \implies I(t) = -m(t)$ (Inverted polarity)

A Costas loop cannot know whether it locked at $0^\circ$ or $180^\circ$. 

### Why RDS is Immune: Differential Manchester Encoding

The RDS standard explicitly accounts for this ambiguity by employing **Differential Manchester (Bi-phase-L)** encoding:
* A binary `1` is encoded by a **phase transition** relative to the previous symbol.
* A binary `0` is encoded by **no transition**.

Because the data is conveyed in the **relative change** between consecutive symbols rather than the absolute sign, the decoded bitstream is identical whether the Costas loop locks at $0^\circ$ or $180^\circ$.

---

## 7. Summary Comparison: Pilot Tripling vs. Costas Loop

| Feature | Pilot Tripling ($3 \times 19\text{ kHz}$) | Costas Loop ($57\text{ kHz}$) |
| :--- | :--- | :--- |
| **Carrier Source** | $19\text{ kHz}$ stereo pilot tone | $57\text{ kHz}$ BPSK modulation sidebands |
| **Mono Station Support** | **Fails** (No pilot tone transmitted) | **Works** (Tracks the $57\text{ kHz}$ RDS carrier directly) |
| **Phase Accuracy** | Subject to transmitter/filter phase offsets | Dynamically tracks and locks to $\Delta \theta = 0$ |
| **Implementation** | Multiplier + bandpass filter | NCO + I/Q mixers + PI loop filter |
| **$180^\circ$ Ambiguity** | None (locked directly to pilot phase) | Yes (resolved by Differential Manchester) |

---

## 8. Receiver Architecture Context: Why Not Use Costas for Mono or Stereo?

A natural question when designing an SDR FM receiver is why the Costas loop is introduced only at the RDS stage, rather than during RF, Mono, or Stereo demodulation. Each processing stage operates on fundamentally different modulation physics:

```text
Receiver Processing Hierarchy:
1. RF Input (100 MHz) ────────► [Polar Discriminator (atan2f)] ──► Wideband MPX
2. MPX Baseband (0-15 kHz) ───► [Low-Pass Filter (<15 kHz)]    ──► Mono Audio (L+R)
3. MPX Stereo (38 kHz DSB-SC) ─► [Pilot Squaring (2 × 19 kHz)]   ──► Stereo Difference (L-R)
4. MPX RDS (57 kHz BPSK) ─────► [Costas Loop / Tracking NCO]    ──► Digital Bitstream
```

### 1. RF to MPX: Frequency Modulation (FM) vs. Amplitude Modulation (AM)
* **Modulation:** Wideband Frequency Modulation (WBFM).
* **Why Costas fails:** In FM, the message is encoded in the instantaneous frequency deviation ($\pm 75\text{ kHz}$ swing), not the phase or amplitude of a stationary carrier. A Costas loop assumes a fixed carrier frequency and attempts to lock phase. Feeding an FM signal into a Costas loop causes it to constantly lose lock as the frequency swings with the music.
* **The Solution:** The **Polar Discriminator (`atan2f`)** extracts the derivative of the I/Q phase angle in a single operation—unconditionally stable, parameter-free, and $100\%$ linear across the full bandwidth.

### 2. Mono Audio ($L + R$): Direct Baseband
* **Modulation:** Unmodulated baseband audio ($0\text{–}15\text{ kHz}$).
* **Why Costas isn't needed:** Mono audio has **no subcarrier**. Once the FM discriminator produces the MPX signal, the mono audio is already centered at $0\text{ Hz}$ (DC). Demodulation requires only an anti-aliasing low-pass filter at $15\text{ kHz}$.

### 3. Stereo Difference ($L - R$ at 38 kHz): DSB-SC vs. Pilot Tone
* **Modulation:** Double-Sideband Suppressed-Carrier (DSB-SC) amplitude modulation.
* **Why Costas is avoidable:** Although DSB-SC is mathematically compatible with a Costas loop, using one on music introduces a major flaw: **The Silence Problem**. During quiet musical passages, or when audio is panned dead-center ($L \approx R$), the difference signal $(L - R)$ drops to zero power. A Costas loop tracking the $38\text{ kHz}$ sidebands would lose lock and wander into noise.
* **The Solution:** Broadcasters provide a continuous, unmodulated **$19\text{ kHz}$ pilot tone**. Squaring the pilot ($\cos^2(\theta) \to \cos(2\theta)$) produces a pristine $38\text{ kHz}$ carrier that never loses lock, even during complete audio silence.

### 4. RDS ($57\text{ kHz}$): Why Costas is the Ideal Match
RDS is the first signal in the pipeline where a Costas loop becomes essential:
* **Continuous Transmission:** RDS streams digital packets 24/7. Even when the music stops, BPSK data transitions continuously excite the subcarrier.
* **Mono Station Compatibility:** Many talk and news stations broadcast in mono (no $19\text{ kHz}$ pilot tone), yet still transmit $57\text{ kHz}$ RDS metadata. A Costas loop recovers the carrier autonomously without requiring a pilot.
* **Phase & Frequency Offset Tracking:** The Costas loop's proportional-integral (PI) filter dynamically compensates for crystal inaccuracies between the transmitter and the SDR hardware.

---

### Demodulation Strategy Comparison

| Receiver Stage | Frequency Band | Modulation | Carrier Present? | Demodulator Technique |
| :--- | :--- | :--- | :--- | :--- |
| **RF Front-End** | $88\text{–}108\text{ MHz}$ | Wideband FM ($\pm 75\text{ kHz}$) | Continuous FM carrier | Polar Discriminator (`atan2f`) |
| **Mono Audio** | $0\text{–}15\text{ kHz}$ | Baseband ($L+R$) | None (already at DC) | Low-Pass Filter ($<15\text{ kHz}$) |
| **Stereo Diff** | $23\text{–}53\text{ kHz}$ | DSB-SC AM ($L-R$) | Suppressed at $38\text{ kHz}$ | Pilot Doubler ($2 \times 19\text{ kHz}$) |
| **RDS Metadata** | $54.6\text{–}59.4\text{ kHz}$ | BPSK ($1,187.5\text{ baud}$) | Suppressed at $57\text{ kHz}$ | **Costas Loop** (or $3 \times 19\text{ kHz}$) |

