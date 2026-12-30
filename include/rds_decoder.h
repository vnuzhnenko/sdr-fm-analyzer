#ifndef RDS_DECODER_H
#define RDS_DECODER_H

#include <stddef.h>

typedef struct rds_decoder rds_decoder_t;

/**
 * TODO add a reference to a callback function(s)
 */
rds_decoder_t* rds_decoder_create(float sample_rate_hz, size_t max_samples);
void rds_decoder_destroy(rds_decoder_t* self);

void rds_decoder_process(rds_decoder_t* self, const float* mpx_in, size_t num_samples);

#endif // RDS_DECODER_H