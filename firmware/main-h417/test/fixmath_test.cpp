// fixmath_test.cpp - host test: every 32-bit conversion (include/fixmath.h, as used in src/board) gives exactly the
// value of the 64-bit expression it replaced, over its whole input range. Build: test/host_tests.bat.
#include <cstdint>
#include <cstdio>
#include <initializer_list>

#include "board_config.h"
#include "board/ProtectLogic.h"
#include "fixmath.h"

static int g_bad;
static long long g_n;

#define SAME(expr32, expr64, x)                                                                        \
    do {                                                                                               \
        const long long a_ = (long long)(expr32), b_ = (long long)(expr64);                           \
        g_n++;                                                                                         \
        if (a_ != b_ && g_bad++ < 10)                                                                  \
            printf("  MISMATCH %s at %lld: %lld vs %lld\n", #expr32, (long long)(x), a_, b_);         \
    } while (0)

static uint32_t uvOf16(uint32_t code) { return (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> CFG_ADC_BITS); }

static uint32_t oldUvToCode(uint64_t uv, uint32_t bits)
{
    const uint64_t c = (uv * (1ull << bits) + CFG_VREF_UV / 2u) / CFG_VREF_UV;
    return (uint32_t)(c > ((1ull << bits) - 1u) ? (1ull << bits) - 1u : c);
}
template <uint32_t BITS>
static uint32_t newUvToCode(uint32_t uv)
{
    const uint32_t c = Fix::mulDivRound<(1u << BITS), CFG_VREF_UV, CFG_VREF_UV>(uv);
    return c > (1u << BITS) - 1u ? (1u << BITS) - 1u : c;
}

static uint32_t oldMaForIset(uint32_t code)
{
    const uint64_t isetUv = ((uint64_t)code * CFG_VREF_UV) >> CFG_ISET_DAC_BITS;
    const uint64_t ccUv   = isetUv * CFG_ISET_DIV_PPM / 1000000u;
    return ccUv > CFG_CC_ZERO_UV ? (uint32_t)((ccUv - CFG_CC_ZERO_UV) / CFG_CC_UV_PER_MA) : 0u;
}

/* Fix::div: at every multiple of D and one under it, and 0xFFFFFFFF: between those the quotient cannot change unseen,
 * because the multiply never falls as a rises. */
template <uint32_t D>
void divOne(uint32_t a) { SAME(Fix::div<D>(a), a / D, a); }

template <uint32_t D>
void divAll()
{
    for (uint64_t m = 0; m <= 0xFFFFFFFFull; m += D) {
        divOne<D>((uint32_t)m);
        divOne<D>(m != 0u ? (uint32_t)m - 1u : 0u);
    }
    divOne<D>(0xFFFFFFFFu);
}

/* the whole 32 bits in steps of a prime, and both ends of every sign */
template <uint32_t D>
void divSteps()
{
    for (uint64_t a = 0u; a <= 0xFFFFFFFFull; a += 211u) {
        SAME(Fix::div<D>((uint32_t)a), (uint32_t)a / D, a);
        SAME(Fix::divS<D>((int32_t)(uint32_t)a), (int32_t)(uint32_t)a / (int32_t)D, a);
    }
    for (uint32_t k = 0u; k < 5000u; k++) {
        for (const uint32_t a : {k, 0u - k, 0x80000000u + k, 0x7FFFFFFFu - k}) {
            SAME(Fix::div<D>(a), a / D, a);
            SAME(Fix::divS<D>((int32_t)a), (int32_t)a / (int32_t)D, a);
        }
    }
}

int main()
{
    divSteps<3u>();
    divSteps<5u>();
    divSteps<1000u>();
    divSteps<2u * CFG_FAST_MEAN_HALVES>();
    divSteps<1000000u / CFG_SHUNT_2R_NV_PER_UA>();
    divAll<100u>();
    divAll<200u>();
    divAll<400u>();
    divAll<641u>();
    divAll<4096u>();
    divAll<78125u>();
    divAll<156250u>();
    divAll<1000000u>();
    divAll<0x7FFFFFFFu>();
    constexpr uint32_t kAds = 6144000u;   // CFG_ADS_FSR_UV(0): written out, MSVC warns on the macro's dead shift branch
    // ADC codes: Adc51701 console, Ovp, Protect, PumpMon (12-bit codes are a subset of 16-bit uv values)
    for (uint32_t code = 0; code < 65536u; code++) {
        const uint32_t uv = uvOf16(code);
        SAME((Fix::mulDiv<1000u, CFG_DIV_LDO_VOLT_PPM, CFG_VREF_UV>(uv)), (uint64_t)uv * 1000u / CFG_DIV_LDO_VOLT_PPM, code);
        SAME((Fix::mulDiv<1000u, CFG_DIV_PSU_PPM, CFG_VREF_UV>(uv)), (uint64_t)uv * 1000u / CFG_DIV_PSU_PPM, code);
        SAME((Fix::mulDiv<10u, CFG_DIV_PSU_PPM, CFG_VREF_UV>(uv)), (uint64_t)uv * 10u / CFG_DIV_PSU_PPM, code);
        SAME((Fix::mulDiv<1000u, CFG_PUMP_VMON_DIV_PPM, CFG_VREF_UV>(uv)), (uint64_t)uv * 1000u / CFG_PUMP_VMON_DIV_PPM, code);
        if (uv > CFG_CV_OFFSET_UV)   // Ovp codeToMv, DAC8551 codes
            SAME((Fix::mulDiv<1000u, CFG_CV_GAIN_PPM, CFG_VREF_UV>(uv - CFG_CV_OFFSET_UV)),
                 (uint64_t)(uv - CFG_CV_OFFSET_UV) * 1000u / CFG_CV_GAIN_PPM, code);
        if (uv > CFG_INA_REF_UV)     // RangeCmp IN2 average
            SAME((Fix::mulDiv<1000u, CFG_SHUNT_20MR_UV_PER_MA, CFG_VREF_UV>(uv - CFG_INA_REF_UV)),
                 (uint64_t)(uv - CFG_INA_REF_UV) * 1000u / CFG_SHUNT_20MR_UV_PER_MA, code);
    }
    // every microvolt 0 .. VREF: uvToCode (DAC8551 16-bit, ISET 12-bit), CC_REF readback
    for (uint32_t uv = 0; uv <= CFG_VREF_UV + 100000u; uv++) {
        SAME(newUvToCode<16u>(uv), oldUvToCode(uv, 16u), uv);
        SAME(newUvToCode<12u>(uv), oldUvToCode(uv, 12u), uv);
        if (uv <= CFG_VREF_UV)
            SAME((Fix::mulDiv<CFG_ISET_DIV_PPM, 1000000u, CFG_VREF_UV>(uv)), (uint64_t)uv * CFG_ISET_DIV_PPM / 1000000u, uv);
    }
    // ISET law both ways
    for (uint32_t code = 0; code < (1u << CFG_ISET_DAC_BITS); code++)
        SAME(ProtectLogic::maForIsetCode(code), oldMaForIset(code), code);
    for (uint32_t ma1000 = 0; ma1000 <= CFG_ISET_MAX_MA * 1000u; ma1000 += 7u) {
        const uint64_t ccOld = CFG_CC_ZERO_UV + (uint64_t)ma1000 * CFG_CC_UV_PER_MA / 1000u;
        const uint32_t ccNew = CFG_CC_ZERO_UV + Fix::mulDiv<CFG_CC_UV_PER_MA, 1000u, CFG_ISET_MAX_MA * 1000u>(ma1000);
        SAME(ccNew, ccOld, ma1000);
        constexpr uint32_t kCcMax = CFG_CC_ZERO_UV + CFG_ISET_MAX_MA * CFG_CC_UV_PER_MA;
        SAME(newUvToCode<CFG_ISET_DAC_BITS>(Fix::mulDiv<1000000u, CFG_ISET_DIV_PPM, kCcMax>(ccNew)),
             oldUvToCode(ccOld * 1000000u / CFG_ISET_DIV_PPM, CFG_ISET_DAC_BITS), ma1000);
    }
    // Setpoints::codeForMv, every mV to 40 V (past full scale both clamp)
    for (uint32_t mv = 1; mv <= 40000u; mv++) {
        const uint64_t uvOld = (uint64_t)mv * CFG_CV_GAIN_PPM / 1000u + CFG_CV_OFFSET_UV;
        const uint32_t uvNew = Fix::mulDiv<CFG_CV_GAIN_PPM, 1000u, 16000u>(mv) + CFG_CV_OFFSET_UV;
        SAME(newUvToCode<16u>(uvNew), oldUvToCode(uvOld, 16u), mv);
    }
    // Ovp window margin, every mV of the envelope
    for (uint32_t mv = 0; mv <= 100000u; mv++)
        SAME((Fix::mulDiv<CFG_OVP_MARGIN_PPM, 1000000u, 100000u>(mv)), (uint64_t)mv * CFG_OVP_MARGIN_PPM / 1000000u, mv);
    // ADS1115 readings (signed, every 3 uV over the largest full scale): SelfTest, Ads1115 console
    for (int32_t uv = -(int32_t)kAds; uv <= (int32_t)kAds; uv += 3) {
        SAME((Fix::mulDivS<1000u, CFG_DIV_OUT_PPM, kAds>(uv)), (int64_t)uv * 1000 / CFG_DIV_OUT_PPM, uv);
        SAME((Fix::mulDivS<1000000u, CFG_DIV_OUT_PPM, kAds>(uv)), (int64_t)uv * 1000000 / CFG_DIV_OUT_PPM, uv);
        if (uv >= 0) {
            SAME((Fix::mulDiv<CFG_SELFTEST_TOL_PPM, 1000000u, kAds>((uint32_t)uv)), (uint64_t)uv * CFG_SELFTEST_TOL_PPM / 1000000u, uv);
            SAME((Fix::mulDiv<1000u, CFG_DIV_OUT_PPM, 2u * kAds>((uint32_t)uv * 2u)), (uint64_t)uv * 2u * 1000u / CFG_DIV_OUT_PPM, uv);
        }
    }
    // Fix::ratio: Ads1115 'ads' SENSE_DIV - OUT_DIV in 1/1000 %
    for (uint32_t m = 1; m <= kAds; m = m * 3u + 1u)
        for (uint32_t d = 0; d <= m * 2u; d += (m / 50u) + 1u)
            SAME(Fix::ratio(d, m, 5u), (uint64_t)d * 100000u / m, d);

    printf("%lld checks, %d wrong\n%s\n", g_n, g_bad, g_bad ? "FIXMATH FAIL" : "FIXMATH PASS");
    return g_bad ? 1 : 0;
}
