#pragma once

#include "Config.h"
#include "model/Modulator.h"
#include "WaveformGenerator.h"
#include "core/utils/Random.h"
#include "core/utils/MathUtils.h"

#include <cstdint>
#include <cmath>
#include <algorithm>

class ModulatorEngine {
public:
    // ADSR envelope states (public for UI visualization)
    enum class ADSRState : uint8_t {
        Idle,       // Envelope inactive (gate off, release complete)
        Attack,     // Rising from 0 to peak
        Decay,      // Falling from peak to sustain level
        Sustain,    // Holding at sustain level
        Release     // Falling from current level to 0
    };

    ModulatorEngine() {}

    void reset() {
        for (int i = 0; i < CONFIG_MODULATOR_COUNT; ++i) {
            _phaseAccumulator[i] = 0;
            _lastRandomValue[i] = 0;
            _randomValueFloat[i] = 0.0f;  // Reset float accumulator
            _currentValue[i] = 0;
            _lastGate[i] = false;
            _targetValue[i] = 0;
            // Seed each modulator's RNG with a unique seed based on index
            // This ensures different random sequences for each modulator
            _rng[i].seed(12345 + i * 6789);
            // ADSR state
            _adsrState[i] = ADSRState::Idle;
            _adsrLevel[i] = 0;
            _adsrTimer[i] = 0;
            _adsrReleaseStartLevel[i] = 0;
        }
        _tickDurationSec = DefaultTickDurationSec;
    }

    // Free-running tick using delta time (for Free mode when clock is stopped)
    void tickFree(const Modulator &modulator, int index, float dt) {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return;
        }

        // Handle Random shape with time-based smoothing (different from tempo-based)
        if (modulator.shape() == Modulator::Shape::Random) {
            // In Free mode, rate represents period in milliseconds
            uint32_t rateMs = modulator.rate() * 10;
            float periodSec = rateMs / 1000.0f;
            if (periodSec <= 0.0f) periodSec = 0.1f;

            // Track phase for determining when to generate new random value
            _phaseAccumulator[index] += freePhaseIncrement(dt, periodSec);
            uint16_t phase = _phaseAccumulator[index] >> 16;

            // Generate new random target value when phase wraps around
            if (phase < _lastPhase[index]) {
                _targetValue[index] = _rng[index].nextRange(255) - 127;
            }
            _lastPhase[index] = phase;

            // Apply time-based smooth interpolation
            float currentFloat = _randomValueFloat[index];
            int target = _targetValue[index];
            int smoothMs = modulator.smooth();

            // Time-based smoothing: use dt directly instead of tempo-based ticks
            if (smoothMs > 0) {
                // Calculate alpha based on dt and smoothing time
                // alpha = dt / smoothTime (in seconds)
                float smoothSec = smoothMs / 1000.0f;
                float alpha = dt / smoothSec;

                // Clamp alpha to reasonable range to prevent overshooting
                alpha = std::min(alpha, 1.0f);

                float diff = target - currentFloat;
                if (std::abs(diff) > 0.01f) {
                    currentFloat = currentFloat + (diff * alpha);
                } else {
                    currentFloat = target;
                }
            } else {
                currentFloat = target;  // Instant change when smooth = 0
            }

            // Store float value and convert to int
            _randomValueFloat[index] = currentFloat;
            int current = static_cast<int>(currentFloat);
            _lastRandomValue[index] = current;

            // Clamp to expected range
            int value = utils::clamp(current, -127, 127);

            // Apply depth (scale to fit 0-127 range when centered)
            value = (value * modulator.depth()) / 254;

            // Center at 64 (middle of 0-127 range)
            value = value + 64;

            // Apply offset
            value += modulator.offset();

            _currentValue[index] = utils::clamp(value, 0, 127);

            // Store processed value in history for visualization (map back to bipolar -127 to +127)
            int historyValue = _currentValue[index] - 64;  // Convert 0-127 back to -64 to +63
            historyValue = historyValue * 2;  // Scale to approximate -127 to +127 range
            _randomHistory[index][_randomHistoryPos[index]] = int8_t(historyValue);
            _randomHistoryPos[index] = (_randomHistoryPos[index] + 1) % RandomHistorySize;
            return;
        }

        // Standard LFO shapes in Free mode
        // In Free mode, rate should be interpreted as absolute frequency
        // rate parameter represents period in milliseconds for Free mode
        uint32_t rateMs = modulator.rate() * 10;  // Scaled to reasonable range (e.g., 100ms to 60s)

        // Calculate phase increment based on elapsed time
        // dt is in seconds, phase is 0-65535 for one cycle
        // phaseIncrement = 65536 * dt / period
        float periodSec = rateMs / 1000.0f;
        if (periodSec <= 0.0f) periodSec = 0.1f;  // Minimum period

        _phaseAccumulator[index] += freePhaseIncrement(dt, periodSec);

        // Add phase offset
        uint32_t phase = (_phaseAccumulator[index] >> 16) + ((uint32_t)modulator.phase() * 65536 / 360);

        // Generate waveform value (not Random - we handled that above)
        int value = WaveformGenerator::generate(modulator.shape(), phase & 0xFFFF);

        // Clamp to expected range first
        value = utils::clamp(value, -127, 127);

        // Apply depth (scales the bipolar waveform)
        value = (value * modulator.depth()) / 254;

        // Center at 64 (middle of 0-127 range)
        value = value + 64;

        // Apply offset
        value += modulator.offset();

        // Clamp to 0-127 for MIDI CC output
        _currentValue[index] = utils::clamp(value, 0, 127);
    }

    void tick(uint32_t tick, const Modulator &modulator, int index, bool gate, float tickDurationSec) {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return;
        }

        _tickDurationSec = (tickDurationSec > 0.f) ? tickDurationSec : DefaultTickDurationSec;
        (void)tick;

        // Handle Random shape in Triggered mode
        if (modulator.shape() == Modulator::Shape::Random &&
            modulator.randomMode() == Modulator::RandomMode::Triggered) {
            // Detect rising edge (gate went from false to true)
            if (gate && !_lastGate[index]) {
                // Generate new random target value on every trigger
                int newTarget = _rng[index].nextRange(255) - 127;
                _targetValue[index] = newTarget;

                // If smooth is 0, immediately snap to new value
                if (modulator.smooth() == 0) {
                    _randomValueFloat[index] = newTarget;
                }
            }
            _lastGate[index] = gate;

            // Apply smooth interpolation using float accumulator for precision
            float currentFloat = _randomValueFloat[index];
            int target = _targetValue[index];
            int smoothMs = modulator.smooth();

            // Calculate slew rate using tempo-aware calculation
            int slewRate = msToTicks(smoothMs);

            // Use exponential smoothing with float precision
            if (slewRate > 1 && smoothMs > 0) {
                // Exponential smoothing: current = current + (target - current) / slewRate
                float diff = target - currentFloat;

                // Only move if we're not at the target
                if (std::abs(diff) > 0.01f) {
                    float alpha = 1.0f / slewRate;
                    currentFloat = currentFloat + (diff * alpha);
                } else {
                    currentFloat = target;  // Snap to target when very close
                }
            } else {
                currentFloat = target;  // Instant change when slewRate = 1 or smooth = 0
            }

            // Store float value and convert to int for output
            _randomValueFloat[index] = currentFloat;
            int current = static_cast<int>(currentFloat);
            _lastRandomValue[index] = current;

            // Clamp to expected range first
            int value = utils::clamp(current, -127, 127);

            // Apply depth (scale to fit 0-127 range when centered)
            value = (value * modulator.depth()) / 254;

            // Center at 64 (middle of 0-127 range)
            value = value + 64;

            // Apply offset
            value += modulator.offset();

            _currentValue[index] = utils::clamp(value, 0, 127);

            // Store processed value in history for visualization (map back to bipolar -127 to +127)
            int historyValue = _currentValue[index] - 64;  // Convert 0-127 back to -64 to +63
            historyValue = historyValue * 2;  // Scale to approximate -127 to +127 range
            _randomHistory[index][_randomHistoryPos[index]] = int8_t(historyValue);
            _randomHistoryPos[index] = (_randomHistoryPos[index] + 1) % RandomHistorySize;
            return;
        }

        // Handle ADSR shape
        if (modulator.shape() == Modulator::Shape::ADSR) {
            // Detect gate changes
            bool gateRising = gate && !_lastGate[index];
            bool gateFalling = !gate && _lastGate[index];
            _lastGate[index] = gate;

            // ADSR state machine
            if (gateRising) {
                // Start attack phase
                _adsrState[index] = ADSRState::Attack;
                _adsrTimer[index] = 0;
                _adsrReleaseStartLevel[index] = _adsrLevel[index];
            } else if (gateFalling && _adsrState[index] != ADSRState::Release) {
                // Start release phase
                _adsrState[index] = ADSRState::Release;
                _adsrTimer[index] = 0;
                _adsrReleaseStartLevel[index] = _adsrLevel[index];
            }

            // Calculate envelope level based on current state
            int level = 0;
            switch (_adsrState[index]) {
            case ADSRState::Idle:
                level = 0;
                break;
            case ADSRState::Attack: {
                int attackMs = modulator.attack();
                if (attackMs == 0) {
                    level = 127;
                    _adsrState[index] = ADSRState::Decay;
                    _adsrTimer[index] = 0;
                } else {
                    int attackTicks = msToTicks(attackMs);
                    _adsrTimer[index]++;
                    level = utils::clamp(static_cast<int>((127 * _adsrTimer[index]) / attackTicks), 0, 127);
                    if (_adsrTimer[index] >= static_cast<uint32_t>(attackTicks)) {
                        level = 127;
                        _adsrState[index] = ADSRState::Decay;
                        _adsrTimer[index] = 0;
                    }
                }
                break;
            }
            case ADSRState::Decay: {
                int decayMs = modulator.decay();
                int sustainLevel = modulator.sustain();
                if (decayMs == 0 || sustainLevel >= 127) {
                    level = sustainLevel;
                    _adsrState[index] = ADSRState::Sustain;
                } else {
                    int decayTicks = msToTicks(decayMs);
                    _adsrTimer[index]++;
                    int decayAmount = 127 - sustainLevel;
                    int decayProgress = utils::clamp(static_cast<int>((decayAmount * _adsrTimer[index]) / decayTicks), 0, decayAmount);
                    level = 127 - decayProgress;
                    if (_adsrTimer[index] >= static_cast<uint32_t>(decayTicks)) {
                        level = sustainLevel;
                        _adsrState[index] = ADSRState::Sustain;
                    }
                }
                break;
            }
            case ADSRState::Sustain:
                level = modulator.sustain();
                break;
            case ADSRState::Release: {
                int releaseMs = modulator.release();
                int startLevel = _adsrReleaseStartLevel[index];
                if (releaseMs == 0) {
                    level = 0;
                    _adsrState[index] = ADSRState::Idle;
                } else {
                    int releaseTicks = msToTicks(releaseMs);
                    _adsrTimer[index]++;
                    int releaseProgress = utils::clamp(static_cast<int>((startLevel * _adsrTimer[index]) / releaseTicks), 0, startLevel);
                    level = startLevel - releaseProgress;
                    if (_adsrTimer[index] >= static_cast<uint32_t>(releaseTicks)) {
                        level = 0;
                        _adsrState[index] = ADSRState::Idle;
                        _adsrReleaseStartLevel[index] = 0;
                    }
                }
                break;
            }
            }

            if (_adsrState[index] != ADSRState::Release) {
                _adsrReleaseStartLevel[index] = level;
            }
            _adsrLevel[index] = level;

            // Apply amplitude scaling (Amplitude is the main level control for ADSR)
            int value = (level * modulator.amplitude()) / 127;

            // Handle bipolar mode for ADSR
            // Note: ADSR does not use depth or offset parameters
            if (modulator.bipolar()) {
                // Bipolar mode: shift from 0-127 range to -64 to +63 range
                value = value - 64;
                // Clamp to bipolar range, but store as 0-127 for internal use
                value = utils::clamp(value, -64, 63) + 64;
            } else {
                // Unipolar mode (default): keep 0-127 range
                value = utils::clamp(value, 0, 127);
            }

            _currentValue[index] = value;
            return;
        }

        // Standard LFO modes (including Random in Clocked mode)

        // Detect gate rising edge for Sync/Retrigger modes
        bool gateRising = gate && !_lastGate[index];
        _lastGate[index] = gate;

        // Handle Retrigger mode (Sync mode runs continuously without resetting)
        if (gateRising && modulator.mode() == Modulator::Mode::Retrigger) {
            // Retrigger mode: restart phase from 0 on each gate
            _phaseAccumulator[index] = 0;
        }

        // Calculate phase increment based on rate
        // tick is called at CONFIG_PPQN (192) per quarter note
        // rate is the period in ticks (e.g., 384 ticks = 1 bar at PPQN=96)
        // But CONFIG_PPQN is 192, so we need to double the rate value
        uint32_t rate = std::max(modulator.rate(), 1) * 2;  // Convert from PPQN=96 to PPQN=192

        // Increment phase based on rate (in ticks). The accumulator is full-scale 32-bit
        // (2^32 = one cycle) so slow rates don't lose the fractional increment
        // (65536 / rate truncated, e.g. a 16-bar LFO ran 6.7% slow).
        uint32_t phaseIncrement = uint32_t(0x100000000ull / rate);
        _phaseAccumulator[index] += phaseIncrement;

        // Add phase offset
        uint32_t phase = (_phaseAccumulator[index] >> 16) + ((uint32_t)modulator.phase() * 65536 / 360);

        // Generate waveform value (-127 to +127, but may sometimes be +128 due to rounding)
        int value = generateWaveform(modulator.shape(), phase & 0xFFFF, index, modulator);

        // Clamp to expected range first
        value = utils::clamp(value, -127, 127);

        // Apply depth (scales the bipolar waveform)
        // depth=127 gives full ±63.5 range (which maps to 0-127 when centered at 64)
        // First scale to ±63 range, then center at 64
        value = (value * modulator.depth()) / 254;  // Divide by 254 instead of 127 to get half range

        // Center at 64 (middle of 0-127 range)
        value = value + 64;

        // Apply offset
        value += modulator.offset();

        // Clamp to 0-127 for MIDI CC output
        _currentValue[index] = utils::clamp(value, 0, 127);

        // Store processed value in history for Random mode visualization
        if (modulator.shape() == Modulator::Shape::Random) {
            int historyValue = _currentValue[index] - 64;
            historyValue = historyValue * 2;
            _randomHistory[index][_randomHistoryPos[index]] = int8_t(historyValue);
            _randomHistoryPos[index] = (_randomHistoryPos[index] + 1) % RandomHistorySize;
        }
    }

    int currentValue(int index) const {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return 0;
        }
        return _currentValue[index];
    }

    // Get current phase (0-65535) for playhead visualization
    uint16_t currentPhase(int index) const {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return 0;
        }
        return _phaseAccumulator[index] >> 16;
    }

    // Get ADSR state for visualization
    ADSRState adsrState(int index) const {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return ADSRState::Idle;
        }
        return _adsrState[index];
    }

    // Get ADSR timer (ticks in current state) for playhead calculation
    uint32_t adsrTimer(int index) const {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return 0;
        }
        return _adsrTimer[index];
    }

    // Get random mode history for scrolling visualization
    int getRandomHistory(int index, int offset) const {
        if (index < 0 || index >= CONFIG_MODULATOR_COUNT) {
            return 0;
        }
        if (offset < 0 || offset >= RandomHistorySize) {
            return 0;
        }
        int pos = (_randomHistoryPos[index] + RandomHistorySize - offset) % RandomHistorySize;
        return _randomHistory[index][pos];
    }

    // Phase increment for one free-running step on a full-scale 32-bit accumulator
    // (2^32 = one cycle). Keeps the fractional part that a 16-bit increment
    // truncated (slow free LFOs ran up to ~8% slow).
    static uint32_t freePhaseIncrement(float dt, float periodSec) {
        float cycles = dt / periodSec;
        cycles -= std::floor(cycles);
        cycles = std::min(cycles, 0.99999994f);  // keep the product below 2^32
        return uint32_t(cycles * 4294967296.0f);
    }

private:
    int generateWaveform(Modulator::Shape shape, uint16_t phase, int modulatorIndex, const Modulator &modulator) {
        // phase is 0-65535 representing 0-360 degrees
        // return value is -127 to +127

        // Handle Random shape separately since it requires state
        if (shape == Modulator::Shape::Random) {
            // Clocked Random mode - generates new random value at each cycle
            // Generate new random target value every cycle (phase wraps from high to low)
            if (phase < _lastPhase[modulatorIndex]) {
                _targetValue[modulatorIndex] = _rng[modulatorIndex].nextRange(255) - 127;
            }
            _lastPhase[modulatorIndex] = phase;

            // Apply smooth interpolation based on Smooth parameter (0-2000ms)
            float currentFloat = _randomValueFloat[modulatorIndex];
            int target = _targetValue[modulatorIndex];
            int smoothMs = modulator.smooth();

            // Calculate slew rate using tempo-aware calculation
            int slewRate = msToTicks(smoothMs);

            // Use exponential smoothing with float precision
            if (slewRate > 1 && smoothMs > 0) {
                float diff = target - currentFloat;
                if (std::abs(diff) > 0.01f) {
                    float alpha = 1.0f / slewRate;
                    currentFloat = currentFloat + (diff * alpha);
                } else {
                    currentFloat = target;
                }
            } else {
                currentFloat = target;  // Instant change when slewRate = 1 or smooth = 0
            }

            // Store float value and convert to int
            _randomValueFloat[modulatorIndex] = currentFloat;
            int current = static_cast<int>(currentFloat);
            _lastRandomValue[modulatorIndex] = current;

            // Return raw value - history will be stored after processing
            return current;
        }

        // Use WaveformGenerator for all other shapes
        return WaveformGenerator::generate(shape, phase);
    }

    /**
     * Calculate slew rate for smooth parameter interpolation
     * Uses tempo-aware calculation for musical timing
     */
    int msToTicks(int ms) const {
        if (ms <= 0) {
            return 1;
        }
        float duration = (_tickDurationSec > 0.f) ? _tickDurationSec : DefaultTickDurationSec;
        float ticks = ms / (duration * 1000.f);
        return std::max(1, static_cast<int>(std::ceil(ticks)));
    }

    static constexpr float DefaultTickDurationSec = 60.f / (120.f * CONFIG_PPQN);

    // Random mode history for scrolling visualization (stores recent values)
    static constexpr int RandomHistorySize = 128;

    uint32_t _phaseAccumulator[CONFIG_MODULATOR_COUNT] = {0};
    int _currentValue[CONFIG_MODULATOR_COUNT] = {0};
    int _lastRandomValue[CONFIG_MODULATOR_COUNT] = {0};
    float _randomValueFloat[CONFIG_MODULATOR_COUNT] = {0.0f};  // Float accumulator for smooth slew
    uint16_t _lastPhase[CONFIG_MODULATOR_COUNT] = {0};
    bool _lastGate[CONFIG_MODULATOR_COUNT] = {false};
    int _targetValue[CONFIG_MODULATOR_COUNT] = {0};
    Random _rng[CONFIG_MODULATOR_COUNT];  // Per-modulator random number generators

    // ADSR envelope state
    ADSRState _adsrState[CONFIG_MODULATOR_COUNT] = {ADSRState::Idle};
    int _adsrLevel[CONFIG_MODULATOR_COUNT] = {0};
    uint32_t _adsrTimer[CONFIG_MODULATOR_COUNT] = {0};
    int _adsrReleaseStartLevel[CONFIG_MODULATOR_COUNT] = {0};
    float _tickDurationSec = DefaultTickDurationSec;

    // Random mode history buffer (circular buffer for scrolling display)
    // stored values are (0..127 - 64) * 2 = -128..126, which is exactly int8_t
    int8_t _randomHistory[CONFIG_MODULATOR_COUNT][RandomHistorySize] = {{0}};
    int _randomHistoryPos[CONFIG_MODULATOR_COUNT] = {0};
};
