#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "rds_decoder.h"
#include "biquad_filter.h"

#define RDS_CENTER_FREQ_HZ  57000.0f  // Center frequency of 57 kHz
#define RDS_BANDWIDTH_HZ    4800.0f   // 4.8 kHz passband around 57 kHz
#define RDS_BPF_Q           (RDS_CENTER_FREQ_HZ / RDS_BANDWIDTH_HZ) // Band pass filter
#define RDS_COSTAS_LPF_HZ   2800.0f   // 2.8 kHz low pass filter applied to Costas Loop output
#define RDS_BAUD_RATE_HZ    1187.5f   // RDS standard baud rate (bits per sec)
#define RDS_CHIP_RATE_HZ    (RDS_BAUD_RATE_HZ * 2.0f) // 2375.0 manchester chips per sec

// Costas loop state
typedef struct {
    float phase;
    float freq_rad;
    float freq_offset;
    float alpha;
    float beta;
} costas_loop_t;

// Symbol synchnonization state
typedef struct {
    // phase state and tuning configuration
    float clock_phase;
    float clock_step;
    float min_clock_step;
    float max_clock_step;
    float kp; // Proportional timing loop gain
    float ki; // Integral timing loop gain

    // sample values
    float prev_sample;
    float mid_sample;
    bool  mid_captured;

    // chip (half of manchester bit) state
    bool has_first_chip;
} symbol_sync_t;

// Differential decoder state
typedef struct {
    uint8_t prev_bit;
} differential_decoder_t;

struct rds_decoder { // self
    biquad_t bpf;
    float *rds_buffer;
    size_t rds_buffer_capacity;

    // Costas Loop
    costas_loop_t costas;
    biquad_t costas_lpf;

    // symbol synchronization
    symbol_sync_t symbol;

    // Differential decoder embedded struct
    differential_decoder_t diff_decoder;
};

static void costas_loop_init(costas_loop_t *costas, float carrier_freq_hz, float sample_rate_hz);
static void symbol_sync_init(symbol_sync_t* symbol, float sample_rate_hz);
static void differential_decoder_init(differential_decoder_t* diff);

rds_decoder_t* rds_decoder_create(float sample_rate_hz, size_t max_samples) {
    if (max_samples == 0) {
        return NULL;
    }

    rds_decoder_t* self = (rds_decoder_t *)calloc(1, sizeof(rds_decoder_t));
    if (!self) return NULL;

    self->rds_buffer_capacity = max_samples;
    self->rds_buffer = (float*)malloc(sizeof(float) * max_samples);
    if (!self->rds_buffer) {
        rds_decoder_destroy(self);
        return NULL;
    }
    biquad_init_bandpass(&self->bpf, RDS_CENTER_FREQ_HZ, RDS_BPF_Q, sample_rate_hz);

    costas_loop_init(&self->costas, RDS_CENTER_FREQ_HZ, sample_rate_hz);
    biquad_init_lowpass(&self->costas_lpf, RDS_COSTAS_LPF_HZ, sample_rate_hz);

    // Symbol synchronization
    symbol_sync_init(&self->symbol, sample_rate_hz);

    differential_decoder_init(&self->diff_decoder);

    return self;
}

void rds_decoder_destroy(rds_decoder_t* self) {
    if (!self) return;
    free(self->rds_buffer);
    free(self);
}

/**
 * Initialization of Costas Loop
 */
static void costas_loop_init(costas_loop_t *costas, float carrier_freq_hz, float sample_rate_hz) {
    costas->phase = 0.0f;
    costas->freq_rad = 2.0f * (float)M_PI * (carrier_freq_hz / sample_rate_hz);
    costas->freq_offset = 0.0f;

    // Loop gains for ~30 Hz loop bandwidth at 250 kSPS
    costas->alpha = 0.008f;
    costas->beta  = (costas->alpha * costas->alpha) * 0.25f;
}

static void symbol_sync_init(symbol_sync_t* sync, float sample_rate_hz) {
    // how much of a chip advances on each sample
    float initial_step = RDS_CHIP_RATE_HZ / sample_rate_hz;

    sync->clock_phase = 0.0f; // the value will be continiously tuned by algorithm
    sync->clock_step = initial_step;
    sync->min_clock_step = initial_step * 0.98f;
    sync->max_clock_step = initial_step * 1.02f;

    // Tuned for smooth lock-in without jitter
    sync->kp = 0.08f;
    sync->ki = 0.002f * initial_step;

    sync->prev_sample = 0.0f;
    sync->mid_sample = 0.0f;
    sync->mid_captured = false;

    sync->has_first_chip = false;
}

/**
 * Initialize differential decoder state
 */
static void differential_decoder_init(differential_decoder_t* diff) {
    diff->prev_bit = 0;
}

/**
 * Demodulate 57 kHz BPSK subcarrier into baseband pulse stream using Costas Loop
 * It returns raw, unfiltered mixer output
 */
static float costas_loop_step(costas_loop_t *loop, const float sample) {
    // Local carrier oscillator reference
    float cos_val = cosf(loop->phase);
    float sin_val = sinf(loop->phase);

    // Downconvert to I/Q sample
    float i_value = sample * cos_val;
    float q_value = -sample * sin_val;

    // Decision-directed phase error: sign(I) * Q
    float sign_i = (i_value >= 0.0f) ? 1.0f : -1.0f;
    float phase_error = sign_i * q_value;

    // Proportional-Integral loop filter
    loop->freq_offset += loop->beta * phase_error;
    float phase_step = loop->freq_rad + loop->freq_offset + (loop->alpha * phase_error);

    // Update local carrier oscillator phase
    loop->phase += phase_step;
    while (loop->phase >= 2.0f * (float)M_PI) {
        loop->phase -= 2.0f * (float)M_PI;
    }
    while (loop->phase < 0.0f) {
        loop->phase += 2.0f * (float)M_PI;
    }

    // Recovered baseband data sample, containing 114 kHz ripples
    return i_value;
}

/**
 * Gardner Symbol Synchronizer + Manchester chip-pair aligner
 */
static bool symbol_sync_step(symbol_sync_t* sync, float sample, uint8_t* out_bit) {
    sync->clock_phase += sync->clock_step;

    if (!sync->mid_captured && sync->clock_phase > 0.5f) {
        sync->mid_sample = sample;
        sync->mid_captured = true;
    }
    if (sync->clock_phase < 1.0f) {
        return false;
    }

    sync->clock_phase -= 1.0f;
    sync->mid_captured = false;

    float prev_peak = sync->prev_sample;
    float curr_peak = sample;

    // Calcuate an error and tune step and phase
    float ted_error = (prev_peak - curr_peak) * sync->mid_sample;

    // Keep error in -1...+1 range
    if (ted_error > 1.0f) ted_error = 1.0f;
    if (ted_error < -1.0f) ted_error = -1.0f;

    // Tune phase and step according to an error
    sync->clock_phase -= sync->kp * ted_error;
    sync->clock_step -= sync->ki * ted_error;

    // Prevent phase and step from deviating too much
    if (sync->clock_step < sync->min_clock_step) sync->clock_step = sync->min_clock_step;
    if (sync->clock_step > sync->max_clock_step) sync->clock_step = sync->max_clock_step;

    sync->prev_sample = curr_peak;

    if (!sync->has_first_chip) {
        sync->has_first_chip = true;
        return false;
    }

    // do both peaks have the same sign?
    if (prev_peak * curr_peak > 0.0f) {
        // We are spanning two neighbor chips of two manchester bits.
        // We have to re-sync to start looking at two chips belonging to the same bit.
        // This is already done by assigning `sync->prev_sample = curr_peak` above.
        return false;
    }

    // determine a bit according to a chip type: faling (+1 -> -1) is 1, rising is 0
    *out_bit = (prev_peak > curr_peak) ? 1 : 0;
    sync->has_first_chip = false;
    return true;
}

/**
 * Differential decoding of the next bit using the previous bit state
 */
static uint8_t differential_decoder_step(differential_decoder_t* diff, uint8_t current_bit) {
    // d[n] = e[n] XOR e[n-1]
    uint8_t data_bit = current_bit ^ diff->prev_bit;
    diff->prev_bit = current_bit;
    return data_bit;
}

// static void crc_check() {
// }

void rds_decoder_process(rds_decoder_t* self, const float* mpx_in, size_t num_samples) {
    if (!self || !mpx_in || num_samples == 0) return;

    size_t max_samples = num_samples > self->rds_buffer_capacity ? self->rds_buffer_capacity : num_samples;
    biquad_process(&self->bpf, mpx_in, self->rds_buffer, max_samples);

    // Carrier recovery & downconversion to baseband symbol pulses (in-place)
    for (size_t n = 0; n < max_samples; n++) {
        self->rds_buffer[n] = costas_loop_step(&self->costas, self->rds_buffer[n]);
    }

    // Remove 114 kHz ripples from Costas Loop output
    biquad_process(&self->costas_lpf, self->rds_buffer, self->rds_buffer, max_samples);

    for (size_t n = 0; n < max_samples; n++) {
        uint8_t biphase_bit;
        if (symbol_sync_step(&self->symbol, self->rds_buffer[n], &biphase_bit)) {
            uint8_t restored_bit = differential_decoder_step(&self->diff_decoder, biphase_bit);
            fprintf(stderr, "%d", restored_bit);
        }
    }

    // TODO
    //crc_check();

    // TODO call a callback with extracted data
}