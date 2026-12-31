
# Differential Manchester Decoding in FM RDS/RBDS

This document explains the role of **Differential Manchester Encoding (Bi-Phase-L with Differential Precoding)** in the Radio Data System (RDS/RBDS) physical layer. It covers the physical and mathematical problems it resolves—such as Costas loop phase ambiguity, clock synchronization, and DC spectral nulls.

---

## 1. The Three Problems in the RDS Physical Layer

In FM broadcast standards (IEC 62106 / NRSC-4-B), RDS streams metadata at **$1,187.5\text{ baud}$** over an amplitude-modulated $57\text{ kHz}$ subcarrier. If data bits were transmitted as raw Non-Return-to-Zero (NRZ) digital levels, three severe physical failure modes would occur:

### Problem 1: Costas Loop $180^\circ$ Phase Ambiguity

In the RDS receiver pipeline, the [Costas Loop](./fm-rds-costas-loop.md) is responsible for:
1. **Subcarrier Frequency & Phase Tracking:** Locking onto the suppressed $57\text{ kHz}$ carrier despite transmitter/receiver crystal drift and unknown phase offsets ($\Delta f, \Delta \theta$).
2. **Coherent Downconversion:** Mixing the $57\text{ kHz}$ bandpass signal down to baseband ($0\text{ Hz}$).
3. **Baseband Signal Recovery:** Producing the continuous In-Phase ($I$) pulse waveform carrying the RDS symbols for the clock synchronizer.

However, because BPSK suppresses the carrier, all BPSK carrier recovery circuits (including Costas loops and squaring loops) have two mathematically stable equilibrium lock states:
* **In-phase ($0^\circ$):** Demodulates true data ($+1 \to 1,\ -1 \to 0$).
* **Anti-phase ($180^\circ$):** Demodulates completely inverted data ($+1 \to 0,\ -1 \to 1$).

Without differential encoding, if the receiver locks to the $180^\circ$ state, every single bit in the transmission is inverted, causing CRC failures and unreadable garbage data.

### Problem 2: Clock Drift During Long Runs of 0s or 1s
In standard NRZ encoding, transmitting repeated bits (such as long strings of zeros in padding or space characters in RadioText) produces a flat, unchanging DC level. Without signal transitions (edges), the receiver's digital clock recovery loop (e.g., Gardner or zero-crossing detector) drifts out of phase, loses symbol timing, and miscounts bits.

### Problem 3: Carrier Leakage and Audio Interference
Any non-zero DC bias in the digital baseband creates an audible discrete spectral spike at $57\text{ kHz}$ after modulation. This discrete tone would cause audible whistles and crosstalk into the adjacent $(L - R)$ stereo difference audio channel ($23\text{–}53\text{ kHz}$).

---

## 2. The Solution: Two-Layer Architecture

### The Intuition: Why Chaining Two Encoders?

These exact vulnerabilities explain why the RDS standard does not modulate raw bipolar bits directly:
* **Manchester (Bi-phase) Encoding** solves the **Clock Synchronization** and **Carrier Leakage** issues:
  * Every bit is split into two halves of opposite polarity ($+1$ followed by $-1$, or $-1$ followed by $+1$).
  * **Guaranteed DC Null:** Because every single bit transmits equal amounts of $+1$ and $-1$ energy within its own symbol window, the DC component is mathematically forced to zero ($\mu = 0$).
  * This creates a deep spectral null (zero power) at $0\text{ Hz}$ in the digital baseband stream, ensuring complete carrier suppression at $57\text{ kHz}$ and eliminating whistling crosstalk in the adjacent stereo difference audio channel ($23\text{–}53\text{ kHz}$).
  * It guarantees a sharp zero-crossing transition at the center of every bit cell, giving the receiver's clock recovery loop a reliable edge to track.
* **Differential Precoding** solves the **$180^\circ$ Costas Loop Phase Ambiguity**:
  * By encoding data into *relative transitions* rather than absolute levels, the bitstream remains identical even if the Costas loop locks upside-down.

Together, the RDS transmitter chains the two layers:

```text
Information Bits d[n] ──► [Differential Precoding] ──► Bi-phase Bits e[n] ──► [Manchester Pulse Shaping] ──► Transmitted Wave
```

### Layer 1: Manchester (Bi-Phase-L) Encoding

Each symbol period $T_b = \frac{1}{1,187.5\text{ Hz}} \approx 842.1\ \mu\text{s}$ is subdivided into two equal half-bit intervals ($t_1$ and $t_2$, each lasting $\approx 421\ \mu\text{s}$):

* **Symbol `1` (Falling Edge):** First half $+1$ (HIGH), second half $-1$ (LOW).
* **Symbol `0` (Rising Edge):** First half $-1$ (LOW), second half $+1$ (HIGH).

```text
Bit Period:       │◄────────────────── T_b (842.1 µs) ──────────────────►│
                  │         First Half          │         Second Half         │
Manchester '1':   │        +1.0 (HIGH)          │         -1.0 (LOW)          │  (Falling edge at midpoint)
Manchester '0':   │        -1.0 (LOW)           │         +1.0 (HIGH)         │  (Rising edge at midpoint)
```

> [!NOTE]
> **Polarity Conventions: G.E. Thomas vs. IEEE 802.3**
> Historically, two opposing conventions exist for Manchester midpoint transitions:
> * **G.E. Thomas (1949) / Bi-Phase-L:** Bit `0` is $\text{LOW} \to \text{HIGH}$ (Rising), Bit `1` is $\text{HIGH} \to \text{LOW}$ (Falling). **This is the convention mandated by FM RDS/RBDS (IEC 62106).**
> * **IEEE 802.3 (10BASE-T Ethernet):** Bit `0` is $\text{HIGH} \to \text{LOW}$ (Falling), Bit `1` is $\text{LOW} \to \text{HIGH}$ (Rising).

#### Key Physical Properties:
1. **Guaranteed Midpoint Transition:** Every bit cell has a mandatory zero-crossing right at its center, guaranteeing clock synchronization edges regardless of how many identical bits are transmitted.
2. **Spectral DC Null at $57\text{ kHz}$:** Because every symbol spends exactly half its duration at $+1$ and half at $-1$, the average DC level is **identically zero**. At RF, this produces a deep spectral null directly at the $57\text{ kHz}$ subcarrier, preventing carrier leakage and audio crosstalk.

---

### Layer 2: Differential Precoding

Differential encoding defines information by **relative changes in state** between successive symbols rather than absolute voltage polarities.

Per the IEC 62106 specification, the differential precoder generates encoded bits $e_n$ from input bits $d_n$:

$$e_n = d_n \oplus e_{n-1}$$

Where $\oplus$ denotes the modulo-2 addition (XOR) operation.

#### Why Differential Encoding Eliminates the $180^\circ$ Ambiguity:
Instead of caring whether a received bit is `0` or `1`, differential decoding only asks: *"Did this Manchester bit **change** from the previous one?"*

If the Costas loop locks inverted ($180^\circ$), every recovered symbol is inverted ($\tilde{e}_n = \overline{e_n}$), yet every transition between consecutive bits stays in the exact same place. Applying the differential decoding equation:

$$\tilde{d}_n = \tilde{e}_n \oplus \tilde{e}_{n-1} = \overline{e_n} \oplus \overline{e_{n-1}}$$

By Boolean logic, inverting both inputs to an XOR gate leaves the output unchanged:
$$\overline{A} \oplus \overline{B} \equiv A \oplus B$$

Therefore:
$$\tilde{d}_n = e_n \oplus e_{n-1} = d_n$$

#### Concrete Bit-by-Bit Example
Suppose the station wants to transmit the 5-bit sequence **`1 0 1 1 0`** (starting from an initial reference bit `0`):

```text
1. Transmitter (Differential Precoding: e[n] = d[n] XOR e[n-1]):
   Original Data d[n]:         1   0   1   1   0
   Encoded Bits  e[n]:    (0)  1   1   0   1   1   <-- Flip on '1', hold on '0'

2. Receiver A — Costas Locks at 0° (Normal):
   Received      e[n]:    (0)  1   1   0   1   1
   Decoded (e[n]^e[n-1]):      1   0   1   1   0   <-- Exact match!
                              (1^0)(1^1)(0^1)(1^0)(1^1)

3. Receiver B — Costas Locks at 180° (All Bits Inverted!):
   Received     ~e[n]:    (1)  0   0   1   0   0
   Decoded (~e[n]^~e[n-1]):    1   0   1   1   0   <-- Exact same match!
                              (0^1)(0^0)(1^0)(0^1)(0^0)
```

> [!NOTE]
> Even if the Costas loop inverts the entire analog waveform, the decoded data bits $d_n$ remain $100\%$ correct and uncorrupted.

---

## 3. Decoding Signal Flow

The software decoder processes the demodulated baseband samples through the following pipeline:

```mermaid
flowchart TD
    In["Raw Baseband Samples (I-channel from Costas Loop)"]

    In --> LPF["2.8 kHz Low-Pass Filter\n(Strips 114 kHz Ripple & Noise)"]

    LPF --> Sync["Gardner Symbol Synchronizer\n(2,375 Hz Chip Rate — 2× Baud)"]

    Sync --> Aligner["Manchester Chip-Pair Aligner & Slicer\n(Pairs Opposite Peaks; Re-syncs if prev × curr > 0)"]

    Aligner --> BiPhase["Recovered Bi-phase Symbol: e[n] ∈ {0, 1}\n(Falling = 1, Rising = 0)"]

    BiPhase --> Diff["Differential Decoder: d[n] = e[n] ^ e[n-1]"]

    Diff --> Out["True Output Data Bit d[n] (1,187.5 baud)"]

    Out --> CRC["Block Framing & CRC Sync (26-bit Blocks)"]

    style In fill:#f96,stroke:#333,stroke-width:2px
    style Diff fill:#6cf,stroke:#333,stroke-width:2px
    style Out fill:#9cf,stroke:#333,stroke-width:2px
```

---

## 4. Summary Table

| Characteristic | Raw NRZ Encoding | Differential Manchester Encoding |
| :--- | :--- | :--- |
| **BPSK Phase Ambiguity** | Corrupts all data on $180^\circ$ lock | **$100\%$ Immune** (XOR preserves relative transitions) |
| **Clock Transitions** | None during repeated 0s or 1s | **Guaranteed transition** at midpoint of every symbol |
| **DC Bias at Baseband** | Varies with data (causes carrier spike) | **Zero DC** (balanced halves create notch at $57\text{ kHz}$) |
| **Bandwidth Requirement** | $1 \times \text{baud rate}$ | $2 \times \text{baud rate}$ (tradeoff for clock and DC properties) |
| **Decoding Complexity** | Simple threshold comparison | Chip-pair peak comparator + 1 XOR operation |


## External References & Interactive Tools

* [Interactive Digital Encoding Diagram Generator](https://danieltongu.github.io/networking-tools/encoding/) – Visual tool for comparing NRZ-L, Manchester, Differential Manchester, and Biphase encodings.
