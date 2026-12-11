#include <unity.h>

#include <array>
#include <cstdint>
#include <optional>

#include "input_processor.h"

using namespace std::chrono_literals;
using namespace terminals;

namespace {

constexpr std::array<EncoderDef, 1> kEncoders = {{{T(M1, 1), T(M1, 2)}}};
constexpr std::array<RotaryDef, 1> kRotaries = {{{{T(M2, 1), T(M2, 2), T(M2, 3), T(M2, 4), T(M2, 5), T(M2, 6)}}}};
constexpr ScannerWiring kWiring{
    .numModules = 3,
    .encoders = kEncoders,
    .rotaries = kRotaries,
    .analog = {AnalogUse::Used, AnalogUse::Unused},
};

constexpr ScanTick kPhaseOneTick{MuxChannel{0}, false, MuxChannel{1}};
constexpr ScanTick kPhaseTwoTick{MuxChannel{6}, false, MuxChannel{7}};

// "pin1 ... pin6", 1 = high (FIRMWARE_PLAN.md §5.3).
constexpr uint8_t bits(const char* pins) {
    uint8_t value = 0;
    for (uint8_t i = 0; i < 6; ++i) {
        if (pins[i] == '1') value = static_cast<uint8_t>(value | (1u << i));
    }
    return value;
}

constexpr Rotary12Sample kPos1{bits("111110"), bits("011110")};
constexpr Rotary12Sample kPos3{bits("111011"), bits("011011")};
constexpr Rotary12Sample kPos5{bits("101111"), bits("001111")};
constexpr Rotary12Sample kPos6{bits("011111"), bits("011111")};
constexpr Rotary12Sample kPos7{bits("111111"), bits("011110")};
constexpr Rotary12Sample kPos12{bits("111111"), bits("011111")};
constexpr Rotary12Sample kGarbage{bits("000000"), bits("000000")};

using Chain = std::array<uint8_t, 3>;
constexpr Chain kNothingActive = {0xFF, 0xFF, 0xFF};

// Raw chain levels with the rotary's pins 1..6 (bits 0..5 of `pins`) set.
Chain withRotary(Chain chain, uint8_t pins) {
    for (int pin = 1; pin <= 6; ++pin) {
        const auto mask = static_cast<uint8_t>(1u << (8 - pin));  // module 2, J1 pin `pin`
        const bool high = ((pins >> (pin - 1)) & 1u) != 0;
        chain[1] = static_cast<uint8_t>(high ? (chain[1] | mask) : (chain[1] & ~mask));
    }
    return chain;
}

Chain withActive(Chain chain, Terminal terminal) {
    chain[terminal.byteIndex()] = static_cast<uint8_t>(chain[terminal.byteIndex()] & ~(1u << terminal.bitInByte()));
    return chain;
}

// The processor driven by a real ScanSchedule, with a knob on the rotary.
struct Rig {
    explicit Rig(InputProcessorConfig config = {}) : processor(kWiring, config) { schedule.poll(now); }

    void run(Micros duration) {
        const Micros end = now + duration;
        while (now < end) {
            now += 10us;
            if (const std::optional<ScanTick> tick = schedule.poll(now)) {
                read(*tick);
            }
        }
    }

    // Runs until the last read in `leaving` before the phase changes has been taken.
    void runToPhaseChange(RotaryPhase leaving) {
        for (;;) {
            now += 10us;
            if (const std::optional<ScanTick> tick = schedule.poll(now)) {
                read(*tick);
                if (tick->lastInSlot && tick->phase() == leaving && phaseOf(tick->next) != leaving) {
                    return;
                }
            }
        }
    }

    void read(const ScanTick& tick) {
        const uint8_t pins = tick.phase() == RotaryPhase::One ? knob.phase1 : knob.phase2;
        processor.onChainRead(withRotary(chain, pins), tick, now);
    }

    InputState state() const {
        InputState s;
        processor.fill(s, now);
        return s;
    }

    int8_t rotary() const { return state().rotaryPos[0]; }

    ScanSchedule schedule{ScanTiming{.tick = 100us, .ticksPerSlot = 3}};
    InputProcessor processor;
    Micros now = 1000us;
    Chain chain = kNothingActive;
    Rotary12Sample knob = kPos1;
};

InputProcessorConfig instantRotary() {
    return {.rotary = {.stable = 0us, .jumpStable = 0us}};
}

void test_fills_wiring_facts() {
    const InputProcessor processor(kWiring);
    InputState state;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_UINT8(3, state.numModules);
    TEST_ASSERT_EQUAL_UINT8(1, state.numEncoders);
    TEST_ASSERT_EQUAL_HEX32(wiringHash(kWiring), state.wiringHash);
    TEST_ASSERT_FALSE(state.ready);
    for (int8_t position : state.rotaryPos) {
        TEST_ASSERT_EQUAL_INT8(kRotaryUnknown, position);
    }
}

void test_leaves_fields_from_elsewhere_alone() {
    const InputProcessor processor(kWiring);
    InputState state;
    state.bootId = 1;
    state.buildId = 2;
    state.diagnostics.scanOverruns = 3;
    state.diagnostics.linkRxErrors = 4;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_UINT32(1, state.bootId);
    TEST_ASSERT_EQUAL_UINT32(2, state.buildId);
    TEST_ASSERT_EQUAL_UINT16(3, state.diagnostics.scanOverruns);
    TEST_ASSERT_EQUAL_UINT16(4, state.diagnostics.linkRxErrors);
}

void test_raw_low_is_active_and_lands_on_its_bit() {
    InputProcessor processor(kWiring);
    processor.onChainRead(withActive(kNothingActive, T(M3, 1)), kPhaseOneTick, 0us);  // first read: as it is
    InputState state;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[1]);
    TEST_ASSERT_EQUAL_HEX8(0x80, state.board[2]);
}

void test_chain_bits_are_debounced() {
    InputProcessor processor(kWiring);
    processor.onChainRead(kNothingActive, kPhaseOneTick, 0us);
    const Chain pressed = withActive(kNothingActive, T(M3, 8));
    processor.onChainRead(pressed, kPhaseOneTick, 100us);
    processor.onChainRead(kNothingActive, kPhaseOneTick, 200us);  // a glitch
    InputState state;
    processor.fill(state, 200us);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[2]);

    for (Micros t = 300us; t <= 700us; t += 100us) {
        processor.onChainRead(pressed, kPhaseOneTick, t);
    }
    processor.fill(state, 700us);
    TEST_ASSERT_EQUAL_HEX8(0x01, state.board[2]);
}

void test_bytes_past_the_module_count_are_ignored() {
    InputProcessor processor(kWiring);
    const std::array<uint8_t, 5> longer = {0xFF, 0xFF, 0xFF, 0x00, 0x00};
    processor.onChainRead(longer, kPhaseOneTick, 0us);
    InputState state;
    processor.fill(state, 0us);
    for (std::size_t i = 0; i < kMaxModules; ++i) {
        TEST_ASSERT_EQUAL_HEX8(0x00, state.board[i]);
    }
}

void test_missing_modules_read_inactive() {
    InputProcessor processor(kWiring);
    const std::array<uint8_t, 1> shorter = {0x00};
    processor.onChainRead(shorter, kPhaseOneTick, 0us);
    InputState state;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_HEX8(0xFF, state.board[0]);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[1]);
    TEST_ASSERT_EQUAL_HEX8(0x00, state.board[2]);
}

// Encoder contacts (A, B) closed by quadrature state, clockwise from the detent.
Chain encoderAt(int state) {
    constexpr bool kA[4] = {false, true, true, false};
    constexpr bool kB[4] = {false, false, true, true};
    Chain chain = kNothingActive;
    if (kA[state % 4]) chain = withActive(chain, T(M1, 1));
    if (kB[state % 4]) chain = withActive(chain, T(M1, 2));
    return chain;
}

void test_encoder_counts_from_every_read_through_bounce() {
    InputProcessor processor(kWiring);
    Micros now = 0us;
    const auto read = [&](int state) {
        processor.onChainRead(encoderAt(state), kPhaseOneTick, now);
        now += 100us;
    };
    read(0);
    for (int state = 1; state <= 4; ++state) {
        read(state);
        read(state - 1);  // bounce
        read(state);
        read(state);
    }
    InputState state;
    processor.fill(state, now);
    TEST_ASSERT_EQUAL_INT16(1, state.encoderCount[0]);
    TEST_ASSERT_EQUAL_INT16(0, state.encoderCount[1]);
    TEST_ASSERT_EQUAL_UINT16(0, state.diagnostics.encoderSkippedStates);
}

constexpr std::array<EncoderDef, 1> kInvertedEncoder = {{{T(M1, 1), T(M1, 2), {StepsPerDetent{4}, true}}}};

void test_encoder_config_comes_from_the_wiring() {
    InputProcessor processor({.numModules = 1, .encoders = kInvertedEncoder});
    for (int state = 0; state <= 4; ++state) {
        processor.onChainRead(encoderAt(state), kPhaseOneTick, Micros{state * 100});
    }
    InputState state;
    processor.fill(state, 1ms);
    TEST_ASSERT_EQUAL_INT16(-1, state.encoderCount[0]);
}

void test_skipped_state_total_wraps() {
    InputProcessor processor(kWiring);
    constexpr int kSkips = 65536 + 5;
    for (int i = 0; i <= kSkips; ++i) {
        processor.onChainRead(encoderAt((i % 2) * 2), kPhaseOneTick, Micros{i});  // both contacts change
    }
    InputState state;
    processor.fill(state, 1s);
    TEST_ASSERT_EQUAL_UINT16(5, state.diagnostics.encoderSkippedStates);
}

void test_no_rotary_pair_without_a_phase_change() {
    InputProcessor processor(kWiring, instantRotary());
    for (int i = 0; i < 30; ++i) {
        processor.onChainRead(withRotary(kNothingActive, kGarbage.phase1), kPhaseOneTick, Micros{i * 100});
    }
    InputState state;
    processor.fill(state, 3ms);
    TEST_ASSERT_EQUAL_INT8(kRotaryUnknown, state.rotaryPos[0]);
    TEST_ASSERT_EQUAL_UINT16(0, state.diagnostics.invalidRotaryCodes);
}

void test_rotary_pair_is_the_two_reads_around_a_phase_change() {
    InputProcessor processor(kWiring, instantRotary());
    processor.onChainRead(withRotary(kNothingActive, kGarbage.phase1), kPhaseOneTick, 0us);
    processor.onChainRead(withRotary(kNothingActive, kPos3.phase1), kPhaseOneTick, 100us);
    InputState state;
    processor.fill(state, 100us);
    TEST_ASSERT_EQUAL_INT8(kRotaryUnknown, state.rotaryPos[0]);

    processor.onChainRead(withRotary(kNothingActive, kPos3.phase2), kPhaseTwoTick, 200us);
    processor.fill(state, 200us);
    TEST_ASSERT_EQUAL_INT8(2, state.rotaryPos[0]);  // position 3
    TEST_ASSERT_EQUAL_UINT16(0, state.diagnostics.invalidRotaryCodes);
}

void test_rotary_pair_from_phase_two_to_phase_one() {
    InputProcessor processor(kWiring, instantRotary());
    processor.onChainRead(withRotary(kNothingActive, kPos5.phase2), kPhaseTwoTick, 0us);
    processor.onChainRead(withRotary(kNothingActive, kPos5.phase1), kPhaseOneTick, 100us);
    InputState state;
    processor.fill(state, 100us);
    TEST_ASSERT_EQUAL_INT8(4, state.rotaryPos[0]);  // position 5
}

void test_rotary_position_through_the_schedule() {
    Rig rig;
    rig.knob = kPos3;
    rig.run(15ms);
    TEST_ASSERT_EQUAL_INT8(kRotaryUnknown, rig.rotary());
    rig.run(15ms);
    TEST_ASSERT_EQUAL_INT8(2, rig.rotary());
}

void test_rotary_invalid_code_is_counted() {
    Rig rig;
    rig.knob = kGarbage;
    rig.run(50ms);
    TEST_ASSERT_EQUAL_INT8(kRotaryUnknown, rig.rotary());
    TEST_ASSERT_EQUAL_UINT16(1, rig.state().diagnostics.invalidRotaryCodes);
}

void test_rotary_phase_mix_between_6_and_7_never_becomes_12() {
    Rig rig;
    rig.knob = kPos6;
    rig.run(30ms);
    TEST_ASSERT_EQUAL_INT8(5, rig.rotary());

    // The knob moves between the last phase-2 read and the first phase-1 read: that pair is
    // phase 1 of position 7 + phase 2 of position 6, the code of position 12.
    rig.runToPhaseChange(RotaryPhase::Two);
    rig.knob = kPos7;
    for (int ms = 0; ms < 40; ++ms) {
        rig.run(1ms);
        TEST_ASSERT_NOT_EQUAL(11, rig.rotary());
    }
    TEST_ASSERT_EQUAL_INT8(6, rig.rotary());  // position 7
    TEST_ASSERT_EQUAL_UINT16(0, rig.state().diagnostics.invalidRotaryCodes);  // the mix was a valid code
}

void test_rotary_contact_state_between_12_and_1_is_not_position_6() {
    Rig rig;
    rig.knob = kPos12;
    rig.run(30ms);
    TEST_ASSERT_EQUAL_INT8(11, rig.rotary());

    rig.knob = kPos6;  // halfway between 12 and 1: the real code of position 6
    for (int ms = 0; ms < 500; ++ms) {
        rig.run(1ms);
        TEST_ASSERT_EQUAL_INT8(11, rig.rotary());
    }
    rig.knob = kPos1;
    rig.run(30ms);
    TEST_ASSERT_EQUAL_INT8(0, rig.rotary());
}

void test_ready_after_the_fill_time_from_the_first_read() {
    InputProcessor processor(kWiring);
    InputState state;
    processor.fill(state, 100ms);
    TEST_ASSERT_FALSE(state.ready);  // nothing read yet

    processor.onChainRead(kNothingActive, kPhaseOneTick, 200ms);
    processor.fill(state, 250ms - 1us);
    TEST_ASSERT_FALSE(state.ready);
    processor.fill(state, 250ms);
    TEST_ASSERT_TRUE(state.ready);
}

void test_custom_ready_time() {
    InputProcessor processor(kWiring, {.readyAfter = 10ms});
    processor.onChainRead(kNothingActive, kPhaseOneTick, 0us);
    InputState state;
    processor.fill(state, 10ms);
    TEST_ASSERT_TRUE(state.ready);
}

void test_analog_used_and_unused_channels() {
    InputProcessor processor(kWiring);
    InputState state;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_UINT16(0, state.analogMv[0]);  // no sample yet

    processor.onAnalog(MuxChannel{0}, 1234, 1ms);
    processor.onAnalog(MuxChannel{1}, 2345, 1ms);
    processor.fill(state, 1ms);
    TEST_ASSERT_EQUAL_UINT16(1234, state.analogMv[0]);
    TEST_ASSERT_EQUAL_UINT16(0, state.analogMv[1]);  // unused: always 0
}

void test_analog_out_of_order_is_counted() {
    InputProcessor processor(kWiring);
    processor.onAnalog(MuxChannel{0}, 1000, 5ms);
    processor.onAnalog(MuxChannel{0}, 1000, 5ms);
    processor.onAnalog(MuxChannel{1}, 1000, 1ms);  // unused: never filtered, never counted
    processor.onAnalog(MuxChannel{1}, 1000, 1ms);
    InputState state;
    processor.fill(state, 5ms);
    TEST_ASSERT_EQUAL_UINT16(1, state.diagnostics.analogOutOfOrder);
}

void test_table_beyond_the_limits_is_clamped() {
    InputProcessor processor({.numModules = 200});
    const std::array<uint8_t, 20> raw{};
    processor.onChainRead(raw, kPhaseOneTick, 0us);
    InputState state;
    processor.fill(state, 0us);
    TEST_ASSERT_EQUAL_UINT8(kMaxModules, state.numModules);
    TEST_ASSERT_EQUAL_HEX8(0xFF, state.board[kMaxModules - 1]);
}

}  // namespace

void setUp() {}
void tearDown() {}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_fills_wiring_facts);
    RUN_TEST(test_leaves_fields_from_elsewhere_alone);
    RUN_TEST(test_raw_low_is_active_and_lands_on_its_bit);
    RUN_TEST(test_chain_bits_are_debounced);
    RUN_TEST(test_bytes_past_the_module_count_are_ignored);
    RUN_TEST(test_missing_modules_read_inactive);
    RUN_TEST(test_encoder_counts_from_every_read_through_bounce);
    RUN_TEST(test_encoder_config_comes_from_the_wiring);
    RUN_TEST(test_skipped_state_total_wraps);
    RUN_TEST(test_no_rotary_pair_without_a_phase_change);
    RUN_TEST(test_rotary_pair_is_the_two_reads_around_a_phase_change);
    RUN_TEST(test_rotary_pair_from_phase_two_to_phase_one);
    RUN_TEST(test_rotary_position_through_the_schedule);
    RUN_TEST(test_rotary_invalid_code_is_counted);
    RUN_TEST(test_rotary_phase_mix_between_6_and_7_never_becomes_12);
    RUN_TEST(test_rotary_contact_state_between_12_and_1_is_not_position_6);
    RUN_TEST(test_ready_after_the_fill_time_from_the_first_read);
    RUN_TEST(test_custom_ready_time);
    RUN_TEST(test_analog_used_and_unused_channels);
    RUN_TEST(test_analog_out_of_order_is_counted);
    RUN_TEST(test_table_beyond_the_limits_is_clamped);
    return UNITY_END();
}
