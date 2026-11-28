#undef NDEBUG
#include <assert.h>
#include <string.h>

#include "rds.h"

static const uint8_t CLEAN[RDS_BLOCKS] = {0U, 0U, 0U, 0U};

/* group 0A: block B carries the segment, block D two characters */
static bool ps_group(rds_t *rds, uint16_t segment, const char *two,
                     const uint8_t errors[RDS_BLOCKS])
{
    const uint16_t block[RDS_BLOCKS] = {
        0x1234U, segment, 0U, (uint16_t)(((uint16_t)(uint8_t)two[0] << 8U) | (uint8_t)two[1])};
    return rds_decode(rds, block, errors);
}

static void rt_group_a(rds_t *rds, uint16_t segment, uint16_t ab, const char *four)
{
    const uint16_t block[RDS_BLOCKS] = {
        0U, (uint16_t)(0x2000U | ((uint32_t)ab << 4U) | segment),
        (uint16_t)(((uint16_t)(uint8_t)four[0] << 8U) | (uint8_t)four[1]),
        (uint16_t)(((uint16_t)(uint8_t)four[2] << 8U) | (uint8_t)four[3])};
    assert(rds_decode(rds, block, CLEAN));
}

static void test_ps_needs_all_segments(void)
{
    rds_t rds;
    rds_reset(&rds);
    assert(ps_group(&rds, 0U, "JA", CLEAN));
    assert(ps_group(&rds, 1U, "ZZ", CLEAN));
    assert(ps_group(&rds, 2U, " F", CLEAN));
    assert(rds.ps[0] == '\0');
    assert(ps_group(&rds, 3U, "M ", CLEAN));
    assert(strcmp(rds.ps, "JAZZ FM ") == 0);
}

static void test_errors_are_rejected(void)
{
    rds_t rds;
    rds_reset(&rds);
    const uint8_t bad_b[RDS_BLOCKS] = {0U, 1U, 0U, 0U};
    const uint8_t bad_d[RDS_BLOCKS] = {0U, 0U, 0U, 1U};
    assert(!ps_group(&rds, 0U, "AB", bad_b));
    assert(ps_group(&rds, 0U, "AB", bad_d)); /* B is clean, the characters are not used */
    for (uint16_t s = 1U; s < 4U; ++s) {
        assert(ps_group(&rds, s, "xx", CLEAN));
    }
    assert(rds.ps[0] == '\0');
}

static void test_non_printable_characters(void)
{
    rds_t rds;
    rds_reset(&rds);
    const char raw[] = {'\x01', 'A'};
    assert(ps_group(&rds, 0U, raw, CLEAN));
    for (uint16_t s = 1U; s < 4U; ++s) {
        assert(ps_group(&rds, s, "BC", CLEAN));
    }
    assert(strcmp(rds.ps, "?ABCBCBC") == 0);
}

static void test_radiotext_end_and_ab_flag(void)
{
    rds_t rds;
    rds_reset(&rds);
    rt_group_a(&rds, 0U, 0U, "Hell");
    rt_group_a(&rds, 1U, 0U, "o\r  ");
    assert(strcmp(rds.rt, "Hello") == 0);
    rt_group_a(&rds, 0U, 1U, "New ");
    assert(strcmp(rds.rt, "New ") == 0);

    /* group 2B: two characters in block D */
    const uint16_t block[RDS_BLOCKS] = {0U, (uint16_t)(0x2800U | (1U << 4U) | 2U), 0U, 0x4F4BU};
    assert(rds_decode(&rds, block, CLEAN));
    assert(rds.rt[4] == 'O' && rds.rt[5] == 'K');
}

static void test_other_groups_are_ignored(void)
{
    rds_t rds;
    rds_reset(&rds);
    const uint16_t block[RDS_BLOCKS] = {0U, 0x4000U, 0x1111U, 0x2222U};
    assert(rds_decode(&rds, block, CLEAN));
    assert(rds.ps[0] == '\0' && rds.rt[0] == '\0');
}

int main(void)
{
    test_ps_needs_all_segments();
    test_errors_are_rejected();
    test_non_printable_characters();
    test_radiotext_end_and_ab_flag();
    test_other_groups_are_ignored();
    return 0;
}
