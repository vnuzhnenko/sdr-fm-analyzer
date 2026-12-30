# FM Station Metadata and the RDS (Radio Data System) Subcarrier

This document explains how FM broadcast stations transmit metadata such as **song titles**, **artist names**, and **station callsigns**, the physics of the **57 kHz RDS subcarrier**, and how digital signal processing (DSP) pipelines extract and decode these data packets.

---

## 1. What is RDS / RBDS?

* **RDS (Radio Data System):** The international standard (IEC 62106) used across Europe, Latin America, Africa, and Asia.
* **RBDS (Radio Broadcast Data System):** The North American standard (NRSC-4-B) used in the United States and Canada, slightly customized for US station callsigns.

RDS embeds a low-bitrate digital data stream into standard commercial FM broadcasts without causing audible interference with analog audio. It operates at a symbol rate of **1,187.5 baud (bits per second)**.

---

## 2. The Composite FM Multiplex (MPX) Spectrum

When an FM station transmits, the audio and data channels are frequency-division multiplexed into a single baseband signal called the **Composite MPX (Multiplex) Signal**:

```text
Composite FM Baseband Spectrum (MPX):
Power
  ▲
  │  [Mono Audio]      [Stereo Difference Audio]     [RDS Subcarrier]
  │     (L + R)         (L - R centered at 38 kHz)    (BPSK Data)
  │  ┌───────────┐  ▲   ┌───────────────────────┐        ┌─────┐
  │  │ 0 - 15 kHz│ 19kHz│      23 - 53 kHz      │       57 kHz │
──┴──┴───────────┴──┴───┴───────────────────────┴────────┴──┴──┴──► Baseband Frequency
                 Pilot                                54.6k - 59.4k
```

### Why 57 kHz?
* **Third Harmonic of the 19 kHz Pilot:** $3 \times 19\text{ kHz} = 57\text{ kHz}$.
* In stereo FM broadcasting, stations transmit a pure sine wave at **19 kHz** (the stereo pilot tone). Receivers double this tone to **38 kHz** to demodulate the $(L - R)$ stereo difference signal.
* Tripling the 19 kHz pilot yields **57 kHz**. Because 57 kHz is phase-locked to the 19 kHz pilot, it lands cleanly in an unused spectral gap beyond the stereo channel, eliminating cross-talk and audible whistle.

---

## 3. Metadata Fields Transmitted over RDS

RDS structures data into standardized groups and fields:

| Field | Full Name | Size | Description & Examples |
| :--- | :--- | :--- | :--- |
| **RT** | **RadioText** | 64 characters | Free-form text displaying **Current Song Title, Artist, Album, Show Name**, or studio text lines (e.g. `"Now Playing: Daft Punk - Get Lucky"`). |
| **RT+** | **RadioText Plus** | Semantic Tags | Metadata pointers specifying exact start/length indices of the Song Title and Artist within the 64-character RT string. |
| **PS** | **Program Service** | 8 characters | The static station name displayed on car dashboards (e.g. `"BBC R1  "`, `"KEXP    "`, `"HIT FM  "`). |
| **PTY** | **Program Type** | 5-bit code (0–31) | Broad genre classification (e.g., *Rock, Pop, News, Jazz, Classical*). |
| **PI** | **Program Identification** | 16-bit hex | Unique country/station code. Used by car receivers to automatically switch frequencies when traveling. |
| **CT** | **Clock Time** | Timestamp | Synchronized UTC date and time broadcast by the station. |
| **AF** | **Alternative Frequencies** | List of Hz | Frequencies of neighboring repeaters transmitting the same broadcast. |
| **TP / TA** | **Traffic Program / Announcement** | 1-bit flags | Triggers vehicle head units to interrupt CD/Bluetooth playback for road traffic bulletins. |

---

## 4. Signal Characteristics & Modulation

* **Subcarrier Frequency:** $f_c = 57\text{ kHz}$.
* **Modulation:** **BPSK** (Binary Phase Shift Keying) with suppressed carrier ($180^\circ$ phase shift per bit change).
* **Bandwidth:** $\pm 2.4\text{ kHz}$ (occupies $54.6\text{ kHz}$ to $59.4\text{ kHz}$).
* **Bit Rate:** $R_b = \frac{57,000\text{ Hz}}{48} = 1,187.5\text{ bps}$.
* **Encoding:** **Differential Manchester (Bi-phase-L)** encoding to ensure DC balance and continuous clock transitions.

### Frame Structure: 104-bit Groups
Data is organized into continuous frames of **104 bits**, subdivided into **4 blocks of 26 bits** each:

```text
 104-bit Group:
┌────────────────────────┬────────────────────────┬────────────────────────┬────────────────────────┐
│     Block 1 (26 bits)  │     Block 2 (26 bits)  │     Block 3 (26 bits)  │     Block 4 (26 bits)  │
├────────────┬───────────┼────────────┬───────────┼────────────┬───────────┼────────────┬───────────┤
│ Information│ Checkword │ Information│ Checkword │ Information│ Checkword │ Information│ Checkword │
│  (16 bits) │ (10 bits) │  (16 bits) │ (10 bits) │  (16 bits) │ (10 bits) │  (16 bits) │ (10 bits) │
└────────────┴───────────┴────────────┴───────────┴────────────┴───────────┴────────────┴───────────┘
```

* **16 Information Bits:** Payload data.
* **10 Checkword / Offset Bits:** Cyclic Redundancy Check (CRC) used for error detection, single-burst error correction, and block boundary synchronization.

### Common Group Types
* **Group `0A` / `0B`:** Broadcasts the 8-character Station Name (`PS`) in 2-character pairs across successive groups.
* **Group `2A` / `2B`:** Broadcasts the 64-character RadioText (`RT`) in 4-character segments.

---

## 5. DSP Pipeline: Extracting RDS in Software

In an SDR receiver, standard audio playback decimates and low-pass filters the demodulated signal to **48 kHz** (audio cutoff $\le 15\text{ kHz}$), discarding the 57 kHz region.

To decode RDS, the receiver taps into the wideband **demodulated composite signal (MPX)** before audio low-pass filtering. The baseband sample rate must satisfy the Nyquist criterion for the 57 kHz subcarrier ($f_s > 2 \times 59.4\text{ kHz} \approx 119\text{ kSPS}$; typically **171 kSPS to 250 kSPS**).

```mermaid
flowchart TD
    A["Raw I/Q Samples (2 MSPS)"] --> B["Digital Downconverter & Filter"]
    B --> C["Decimated I/Q (~250 kSPS)"]
    C --> D["FM Polar Discriminator (atan2f)"]
    
    D --> E["Wideband Composite Baseband (MPX)"]
    
    E --> F["Audio Low-Pass Filter (under 15 kHz)"]
    F --> G["Fractional Resampler (48 kHz)"]
    G --> H["Speaker Audio (int16 PCM)"]
    
    E --> I["Bandpass Filter (54.6 - 59.4 kHz)"]
    I --> J["Costas Loop (57 kHz Carrier Recovery)"]
    J --> K["Symbol Synchronizer (1187.5 baud)"]
    K --> L["Differential Manchester Decoder"]
    L --> M["Block Sync & CRC Check (26-bit Blocks)"]
    M --> N["RDS Group Parser (Groups 0A, 2A)"]
    N --> O["Station Metadata (Song Title, Artist, PS)"]

    style E fill:#f96,stroke:#333,stroke-width:2px
    style I fill:#6c9,stroke:#333,stroke-width:2px
    style O fill:#6cf,stroke:#333,stroke-width:2px
```

### Key Stages in the RDS Chain

1. **Bandpass Filtering:** A digital FIR/IIR bandpass filter centered at $57\text{ kHz}$ isolates the RDS subcarrier and eliminates audio/stereo components.
2. **Carrier Synchronization (Costas Loop):** Because BPSK suppresses the carrier, a Costas loop or frequency-doubling circuit recovers the phase of the $57\text{ kHz}$ reference carrier.
3. **Symbol Timing Recovery:** A digital clock recovery loop (e.g. Gardner or Mueller-Müller algorithm) locks to the $1,187.5\text{ Hz}$ bit transitions.
4. **Bi-Phase Decoding:** Differential Manchester decoding converts edge transitions back into raw binary ones and zeros.
5. **Syndrome & Frame Synchronization:** The receiver slides a 10-bit polynomial across the incoming bitstream until known RDS offset words match, establishing block boundaries (Blocks 1 through 4).
6. **Group Parsing:** Reconstructs the 64-character RadioText string as new Group 2A frames arrive.
