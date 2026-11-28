#include "rds.h"

#include <string.h>

#define BLOCK_B 1U
#define BLOCK_C 2U
#define BLOCK_D 3U
#define GROUP_PS 0U
#define GROUP_RT 2U
#define RT_END 0x0DU
#define NO_FLAG 0xFFU
#define ALL_PS_SEGMENTS 0x0FU

static char rds_char(uint8_t c)
{
    return ((c >= 0x20U) && (c < 0x7FU)) ? (char)c : '?';
}

void rds_reset(rds_t *rds)
{
    (void)memset(rds, 0, sizeof(*rds));
    rds->rt_flag = NO_FLAG;
}

static void decode_ps(rds_t *rds, uint16_t b, uint16_t d)
{
    const uint32_t at = ((uint32_t)b & 3U) * 2U;
    rds->ps_work[at] = rds_char((uint8_t)(d >> 8U));
    rds->ps_work[at + 1U] = rds_char((uint8_t)(d & 0xFFU));
    rds->ps_segments = (uint8_t)(rds->ps_segments | (1U << ((uint32_t)b & 3U)));
    if (rds->ps_segments == ALL_PS_SEGMENTS) {
        (void)memcpy(rds->ps, rds->ps_work, COMFORT_PS_LEN);
        rds->ps_segments = 0U;
    }
}

static void decode_rt(rds_t *rds, const uint16_t block[RDS_BLOCKS],
                      const uint8_t errors[RDS_BLOCKS])
{
    const uint16_t b = block[BLOCK_B];
    const uint8_t flag = (uint8_t)((b >> 4U) & 1U);
    if (flag != rds->rt_flag) {
        (void)memset(rds->rt, 0, sizeof(rds->rt));
        rds->rt_flag = flag;
    }
    const bool version_b = ((b >> 11U) & 1U) != 0U;
    const uint16_t c = block[BLOCK_C];
    const uint16_t d = block[BLOCK_D];
    uint8_t text[4];
    uint32_t count = 0U;
    uint32_t at;
    if (version_b) {
        if (errors[BLOCK_D] != 0U) {
            return;
        }
        text[0] = (uint8_t)(d >> 8U);
        text[1] = (uint8_t)(d & 0xFFU);
        count = 2U;
        at = ((uint32_t)b & 0x0FU) * 2U;
    } else {
        if ((errors[BLOCK_C] != 0U) || (errors[BLOCK_D] != 0U)) {
            return;
        }
        text[0] = (uint8_t)(c >> 8U);
        text[1] = (uint8_t)(c & 0xFFU);
        text[2] = (uint8_t)(d >> 8U);
        text[3] = (uint8_t)(d & 0xFFU);
        count = 4U;
        at = ((uint32_t)b & 0x0FU) * 4U;
    }
    bool ended = false;
    for (uint32_t i = 0U; (i < count) && !ended && ((at + i) < COMFORT_RT_LEN); ++i) {
        if (text[i] == RT_END) {
            rds->rt[at + i] = '\0';
            ended = true;
        } else {
            rds->rt[at + i] = rds_char(text[i]);
        }
    }
}

bool rds_decode(rds_t *rds, const uint16_t block[RDS_BLOCKS], const uint8_t errors[RDS_BLOCKS])
{
    /* error-free blocks only: corrected ones garble names on a weak signal */
    if (errors[BLOCK_B] != 0U) {
        return false;
    }
    const uint32_t group = (uint32_t)block[BLOCK_B] >> 12U;
    if (group == GROUP_PS) {
        if (errors[BLOCK_D] == 0U) {
            decode_ps(rds, block[BLOCK_B], block[BLOCK_D]);
        }
    } else if (group == GROUP_RT) {
        decode_rt(rds, block, errors);
    } else {
        /* other groups are not shown */
    }
    return true;
}
