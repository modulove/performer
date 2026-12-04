#include "MidiOutputEngine.h"
#include "Engine.h"

#include "model/Model.h"
#include "model/MidiOutput.h"
#include "model/Settings.h"

#include "core/midi/MidiMessage.h"

#include <cstring>

MidiOutputEngine::MidiOutputEngine(Engine &engine, Model &model):
    _engine(engine),
    _midiOutput(model.project().midiOutput()),
    _matrixRouter(model.project().matrixRouter()),
    _userSettings(model.settings().userSettings())
{
    static const char * const cvRangeKeys[4] = { "cvinrange1", "cvinrange2", "cvinrange3", "cvinrange4" };
    static const char * const cvModeKeys[4]  = { "cvinmode1",  "cvinmode2",  "cvinmode3",  "cvinmode4"  };
    for (int i = 0; i < 4; ++i) {
        _cvInRange[i] = _userSettings.get<CvInputRangeSetting>(cvRangeKeys[i]);
        _cvInMode[i] = _userSettings.get<CvInputModeSetting>(cvModeKeys[i]);
    }
    memset(_matrixLastSent, 0xFF, sizeof(_matrixLastSent));
}

void MidiOutputEngine::reset() {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        resetOutput(outputIndex);
    }
    memset(_matrixLastSent, 0xFF, sizeof(_matrixLastSent));
}

void MidiOutputEngine::update(bool forceSendCC) {
    // determine the rate for sending MIDI CC events:
    // 3250 bytes per second
    // 3 bytes per message
    // 16 outputs
    // gives roughly 67 events per second per track
    // be conservative and make this 50 events per second
    bool sendCC = forceSendCC;
    uint32_t ticks = os::ticks();
    // subtraction form is safe across tick counter wrap-around
    if (ticks - _lastSendCCTicks >= os::time::ms(1000 / 50)) {
        sendCC = true;
        _lastSendCCTicks = ticks;
    }

    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        auto &outputState = _outputStates[outputIndex];

        // check if event or target has changed
        if (outputState.event != output.event() || outputState.target != output.target()) {
            resetOutput(outputIndex);
            outputState.event = output.event();
            outputState.target = output.target();
        }

        if (!outputState.requests) {
            continue;
        }

        MidiPort port = MidiPort(output.target().port());
        int channel = output.target().channel();

        // send slide requests
        if (outputState.hasRequest(OutputState::Slide)) {
            sendMidi(port, MidiMessage::makeControlChange(channel, 65, outputState.slide ? 127 : 0));
            outputState.clearRequest(OutputState::Slide);
        }

        // send note requests
        if (outputState.hasRequest(OutputState::NoteOn | OutputState::NoteOff)) {
            int note = int(output.noteSource()) <= int(MidiOutput::Output::NoteSource::LastTrack) ?
                outputState.note :
                int(output.noteSource()) - int(MidiOutput::Output::NoteSource::FirstNote);

            int velocity = int(output.velocitySource()) <= int(MidiOutput::Output::VelocitySource::LastTrack) ?
                outputState.velocity :
                int(output.velocitySource()) - int(MidiOutput::Output::VelocitySource::FirstVelocity);

            // ignore note on/off if same note is played (tied notes)
            if (outputState.hasRequest(OutputState::NoteOn) && outputState.hasRequest(OutputState::NoteOff) && note == outputState.activeNote) {
                outputState.clearRequest(OutputState::NoteOn | OutputState::NoteOff);
            }

            if (outputState.hasRequest(OutputState::NoteOn) && outputState.activeNote != note) {
                sendMidi(port, MidiMessage::makeNoteOn(channel, note, velocity));
            }

            if (outputState.hasRequest(OutputState::NoteOff) && outputState.activeNote != -1) {
                sendMidi(port, MidiMessage::makeNoteOff(channel, outputState.activeNote));
                outputState.activeNote = -1;
            }

            if (outputState.hasRequest(OutputState::NoteOn) && outputState.activeNote != -1 && outputState.activeNote != note) {
                sendMidi(port, MidiMessage::makeNoteOff(channel, outputState.activeNote));
                outputState.activeNote = -1;
            }

            if (outputState.hasRequest(OutputState::NoteOn)) {
                outputState.activeNote = note;
            }

            outputState.clearRequest(OutputState::NoteOn | OutputState::NoteOff);
        }

        // send control change requests
        if (sendCC && outputState.hasRequest(OutputState::ControlChange)) {
            sendMidi(port, MidiMessage::makeControlChange(channel, output.controlNumber(), outputState.control));
            outputState.clearRequest(OutputState::ControlChange);
        }
    }
}

void MidiOutputEngine::sendGate(int trackIndex, bool gate) {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        auto &outputState = _outputStates[outputIndex];

        if (output.takesGateFromTrack(trackIndex)) {
            outputState.setRequest(gate ? OutputState::NoteOn : OutputState::NoteOff);
        }
    }
}

void MidiOutputEngine::sendSlide(int trackIndex, bool slide) {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        auto &outputState = _outputStates[outputIndex];

        if (output.takesNoteFromTrack(trackIndex)) {
            if (slide != outputState.slide) {
                outputState.slide = slide;
                outputState.setRequest(OutputState::Slide);
            }
        }
    }
}

void MidiOutputEngine::sendCv(int trackIndex, float cv) {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        auto &outputState = _outputStates[outputIndex];

        if (output.takesNoteFromTrack(trackIndex)) {
            outputState.note = clamp(60 + int(std::floor(cv * 12.f + 0.01f)), 0, 127);
        }

        if (output.takesVelocityFromTrack(trackIndex)) {
            outputState.velocity = clamp(int(std::floor(cv * (127.f / 5.f))), 0, 127);
        }

        if (output.takesControlFromTrack(trackIndex)) {
            int8_t value = clamp(int(std::floor(cv * (127.f / 5.f))), 0, 127);
            if (value != outputState.control) {
                outputState.control = value;
                outputState.setRequest(OutputState::ControlChange);
            }
        }
    }
}

void MidiOutputEngine::sendProgramChange(int channel, int programNumber) {
    auto pgmChangeMessage = MidiMessage::makeProgramChange(channel, programNumber);

    sendMidi(MidiPort::Midi, pgmChangeMessage);
    sendMidi(MidiPort::UsbMidi, pgmChangeMessage);
}

void MidiOutputEngine::sendMalekkoSelectHandshake(int channel) {
    sendMidi(MidiPort::Midi, MidiMessage::makeControlChange(channel, 20, 127));
    sendMidi(MidiPort::Midi, MidiMessage::makeControlChange(channel, 16, 64));
}

void MidiOutputEngine::sendMalekkoSelectReleaseHandshake(int channel) {
    sendMidi(MidiPort::Midi, MidiMessage::makeControlChange(channel, 20, 0));
}

void MidiOutputEngine::sendMalekkoSaveHandshake(int channel) {
    sendMidi(MidiPort::Midi, MidiMessage::makeControlChange(channel, 16, 127));
}

void MidiOutputEngine::resetOutput(int outputIndex) {
    auto &outputState = _outputStates[outputIndex];

    MidiPort port = MidiPort(outputState.target.port());
    int channel = outputState.target.channel();

    if (outputState.activeNote >= 0) {
        sendMidi(port, MidiMessage::makeNoteOff(channel, outputState.activeNote));
    }

    if (outputState.event == MidiOutput::Output::Event::Note) {
        // portamento off
        sendMidi(port, MidiMessage::makeControlChange(channel, 65, 0));
        // all sound off
        sendMidi(port, MidiMessage::makeControlChange(channel, 120, 0));
    }

    outputState.reset();
}

void MidiOutputEngine::sendMidi(MidiPort port, const MidiMessage &message) {
    // MidiMessage::dump(message);
    // always use cable 0
    _engine.sendMidi(port, 0, message);
}

void MidiOutputEngine::sendCvIn(int cvInIndex, float cv) {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        if (output.event() == MidiOutput::Output::Event::ControlChange) {
            auto controlSource = output.controlSource();
            if (controlSource >= MidiOutput::Output::ControlSource::FirstCvIn &&
                controlSource <= MidiOutput::Output::ControlSource::LastCvIn) {
                int sourceIndex = int(controlSource) - int(MidiOutput::Output::ControlSource::FirstCvIn);
                if (sourceIndex == cvInIndex) {
                    int ccValue = cvInToCcValue(cvInIndex, cv);
                    MidiPort port = MidiPort(output.target().port());
                    int channel = output.target().channel();
                    sendMidi(port, MidiMessage::makeControlChange(channel, output.controlNumber(), ccValue));
                }
            }
        }
    }
}

int MidiOutputEngine::cvInToCcValue(int cvInIndex, float cv) const {
    // read per-channel CV input range and mode settings
    float range = 5.0f;
    bool unipolar = false;
    if (cvInIndex >= 0 && cvInIndex < 4) {
        if (auto *s = _cvInRange[cvInIndex]) {
            range = s->getValue();
        }
        if (auto *s = _cvInMode[cvInIndex]) {
            unipolar = s->getValue() != 0;
        }
    }
    if (!(range > 0.f)) {
        range = 5.0f;
    }

    if (unipolar) {
        return clamp(int(cv / range * 127.0f), 0, 127);
    }
    return clamp(int((cv + range) / (2.0f * range) * 127.0f), 0, 127);
}

void MidiOutputEngine::sendMatrixRouter() {
    // Matrix Router phase 1: MOD / CV-in sources -> MIDI CC destinations.
    // Called from the engine task at the ~50Hz CC rate; a CC is only sent
    // when its value changed (48 connections x 1 byte of state).
    for (int i = 0; i < MatrixRouter::MaxConnections; ++i) {
        const auto &c = _matrixRouter.connection(i);

        // dstCh > 15 are the SEQ/CV-out destination encodings (not implemented
        // in the engine yet); amount 0 is documented as transparent = inactive
        if (c.isEmpty() || c.dstCh > 15 || c.amount == 0) {
            _matrixLastSent[i] = 0xFF;
            continue;
        }

        int base;  // source value mapped to 0..127
        if (c.srcType == MatrixRouter::SrcMod && c.srcIndex < CONFIG_MODULATOR_COUNT) {
            base = _engine.modulatorEngine().currentValue(c.srcIndex);
        } else if (c.srcType == MatrixRouter::SrcCVIn && c.srcIndex < CONFIG_CV_INPUT_CHANNELS) {
            base = cvInToCcValue(c.srcIndex, _engine.cvInput().channel(c.srcIndex));
        } else {
            continue;  // NOTE sources not implemented in the engine yet
        }

        // bipolar attenuverter around centre: +100 = full range, -100 = inverted
        int value = clamp(64 + ((base - 64) * c.amount) / 100, 0, 127);

        if (uint8_t(value) != _matrixLastSent[i]) {
            _matrixLastSent[i] = uint8_t(value);
            MidiMessage message = MidiMessage::makeControlChange(c.dstCh, c.dstCC, value);
            sendMidi(MidiPort::Midi, message);
            sendMidi(MidiPort::UsbMidi, message);
        }
    }
}

void MidiOutputEngine::sendModulator(int modulatorIndex, int value) {
    for (int outputIndex = 0; outputIndex < CONFIG_MIDI_OUTPUT_COUNT; ++outputIndex) {
        const auto &output = _midiOutput.output(outputIndex);
        if (output.event() == MidiOutput::Output::Event::ControlChange) {
            auto controlSource = output.controlSource();
            if (controlSource >= MidiOutput::Output::ControlSource::FirstModulator &&
                controlSource <= MidiOutput::Output::ControlSource::LastModulator) {
                int sourceIndex = int(controlSource) - int(MidiOutput::Output::ControlSource::FirstModulator);
                if (sourceIndex == modulatorIndex) {
                    // Read target directly from output config (not from cached state)
                    MidiPort port = MidiPort(output.target().port());
                    int channel = output.target().channel();
                    sendMidi(port, MidiMessage::makeControlChange(channel, output.controlNumber(), value));
                }
            }
        }
    }
}
