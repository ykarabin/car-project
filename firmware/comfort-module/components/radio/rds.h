#ifndef COMFORT_MODULE_RDS_H
#define COMFORT_MODULE_RDS_H

#include <stdbool.h>
#include <stdint.h>

#include "comfort_link.h"

#define RDS_BLOCKS 4U

typedef struct {
    char ps[COMFORT_PS_LEN + 1U];
    char rt[COMFORT_RT_LEN + 1U];
    char ps_work[COMFORT_PS_LEN];
    uint8_t ps_segments;
    uint8_t rt_flag;
} rds_t;

void rds_reset(rds_t *rds);
/* Blocks A..D with their error counts (0 = clean). Returns false when block B is not clean. */
bool rds_decode(rds_t *rds, const uint16_t block[RDS_BLOCKS], const uint8_t errors[RDS_BLOCKS]);

#endif
