/*
 * outboard.h - what the real board/OutputSeq.cpp needs around it, for a test that links it: the two DACs, relay and regulator as one
 * switch g_on. Included once. The test brings millis(), micros(), and Cal's vsetReqUv, outUvOf and isetReqUa, real or its own.
 */
#pragma once
#include "../src/board/Cal.h"
#include "../src/board/ChargePump.h"
#include "../src/board/OutputSeq.h"
#include "../src/board/Ovp.h"
#include "../src/board/Relay.h"
#include "../src/board/SelfTest.h"
#include "../src/board/Setpoints.h"
#include "../src/board/SourceEnable.h"
#include "../src/board/SourceMode.h"
#include "../src/board/ZeroAll.h"
#include "board_config.h"

static uint32_t g_uaNow, g_isetAsk, g_sends;   /* the limit in force, what the DAC was asked for, settings sent */
static bool     g_on = true;

/* the DAC: 250 uV a code through the calibration in force, as Setpoints does it */
static uint16_t g_code, g_target;
static uint32_t g_goal;
uint16_t Setpoints::codeForMv(uint32_t mv, bool cal) { return (uint16_t)((cal ? Cal::vsetReqUv((int32_t)mv * 1000) : (int32_t)mv * 1000) / 250); }
int32_t  Setpoints::outUv(uint32_t code) { return Cal::outUvOf(code, (int32_t)code * 250); }
void     Setpoints::vsetRaw(uint16_t code) { g_code = g_target = code; g_goal = 0u; }
void     Setpoints::vsetMv(uint32_t mv) { vsetRaw(codeForMv(mv)); g_goal = mv; g_sends++; }
void     Setpoints::vsetJump(uint32_t mv) { vsetMv(mv); }
void     Setpoints::vsetNow0() { vsetRaw(0u); }
uint16_t Setpoints::vsetUserCode() { return g_code; }
uint16_t Setpoints::vsetCode() { return g_code; }
uint16_t Setpoints::vsetTargetCode() { return g_target; }
bool     Setpoints::vsetAtZero() { return g_code == 0u; }
uint32_t Setpoints::goalMv() { return g_goal; }
void     Setpoints::isetStart(bool) {}
void     Setpoints::isetSetUa(uint32_t ua, bool cal, bool) { g_uaNow = ua; g_isetAsk = cal ? Cal::isetReqUa(ua) : ua; g_sends++; }
uint32_t Ovp::limitMv() { return CFG_OVP_DEFAULT_MV; }
uint32_t Ovp::targetMv() { return g_code / 4u; }
bool     Ovp::outMv(uint32_t &mv, uint32_t) { mv = g_code / 4u; return true; }
void     Ovp::contact(bool) {}
const char *Relay::closeK1() { g_on = true; return nullptr; }
void     Relay::openK1() {}
void     Relay::letDown() {}
bool     Relay::holding() { return false; }
const char *SourceEnable::cos(bool on) { g_on = on; return nullptr; }
void     SourceEnable::lmr(bool) {}
bool     SourceEnable::lmrGood() { return true; }
bool     SelfTest::running() { return false; }
uint32_t SelfTest::postsMv() { return 0u; }
void     SelfTest::postsForget() {}
namespace SourceMode {
bool startAt(uint32_t &, uint32_t &) { return false; }
bool active() { return false; }
bool sequence() { return false; }
void newVoltage() {}
uint32_t stepUa() { return 0u; }
uint32_t topMv() { return 0u; }
uint32_t topUa() { return 0u; }
}
namespace ZeroAll { void cancel() {} }
ChargePump::Range ChargePump::asked() { return Range::Auto; }
bool     Relay::k1Closed() { return g_on; }
bool     Relay::discharging() { return false; }
bool     SourceEnable::cosOn() { return g_on; }
bool     SourceEnable::lmrOn() { return g_on; }
