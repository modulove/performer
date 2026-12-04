#include "MidiOutputPage.h"

#include "Pages.h"

#include "model/FileManager.h"

#include "ui/painters/WindowPainter.h"
#include "ui/LedPainter.h"

#include "core/utils/StringBuilder.h"

MidiOutputPage::MidiOutputPage(PageManager &manager, PageContext &context) :
    BasePage(manager, context)
{
}

void MidiOutputPage::reset() {
    _selectedOutput = 0;
    _selectedFunction = Function::Target;
}

void MidiOutputPage::enter() {
    // load CCMAP.TXT on the file task (FatFS is not reentrant, so the UI task
    // must not touch the card while the file task may be using it)
    auto &labels = _model.ccLabels();
    if (!labels.isLoaded() && FileManager::volumeMounted() && !FileManager::taskPending()) {
        FileManager::task([&labels] () {
            return labels.load() ? fs::OK : fs::NO_FILE;
        }, [] (fs::Error) {});
    }
}

void MidiOutputPage::exit() {
}

void MidiOutputPage::draw(Canvas &canvas) {
    WindowPainter::clear(canvas);
    const char *mapTitle = _model.ccLabels().currentTitle();
    FixedStringBuilder<32> headerStr;
    if (mapTitle) {
        headerStr("OUT %d  %s", _selectedOutput + 1, mapTitle);
    } else {
        headerStr("OUT %d  MIDI OUTPUT", _selectedOutput + 1);
    }
    WindowPainter::drawHeader(canvas, _model, _engine, headerStr);

    auto &output = _project.midiOutput().output(_selectedOutput);

    // Build function names array dynamically based on event type
    const char *functionNames[5];
    functionNames[0] = "TARGET";
    functionNames[1] = "EVENT";

    if (output.isNoteEvent()) {
        functionNames[2] = "GATE";
        functionNames[3] = "NOTE";
        functionNames[4] = "VEL";
    } else if (output.isControlChangeEvent()) {
        functionNames[2] = "CC#";
        functionNames[3] = "SOURCE";
        functionNames[4] = "";
    } else {
        functionNames[2] = "";
        functionNames[3] = "";
        functionNames[4] = "";
    }

    // Draw footer tabs
    WindowPainter::drawFooter(canvas, functionNames, pageKeyState(), int(_selectedFunction));

    // Draw parameter value centered with larger, bold text
    canvas.setBlendMode(BlendMode::Set);
    canvas.setColor(Color::Bright);
    canvas.setFont(Font::Small);

    FixedStringBuilder<32> valueStr;

    switch (_selectedFunction) {
    case Function::Target:
        output.target().print(valueStr);
        break;
    case Function::Event:
        output.printEvent(valueStr);
        break;
    case Function::Param1:
        if (output.isNoteEvent()) {
            output.printGateSource(valueStr);
        } else if (output.isControlChangeEvent()) {
            int cc = output.controlNumber();
            const char *lbl = _model.ccLabels().label(cc);
            if (lbl) {
                valueStr("%s", lbl);
            } else {
                output.printControlNumber(valueStr);
            }
        }
        break;
    case Function::Param2:
        if (output.isNoteEvent()) {
            output.printNoteSource(valueStr);
        } else if (output.isControlChangeEvent()) {
            output.printControlSource(valueStr);
        }
        break;
    case Function::Param3:
        if (output.isNoteEvent()) {
            output.printVelocitySource(valueStr);
        }
        break;
    }

    // Center the text horizontally and vertically in the main area
    // Display area is 256x64, header is ~12px, footer is ~10px
    canvas.drawTextCentered(0, 16, 256, 32, valueStr);
}

void MidiOutputPage::updateLeds(Leds &leds) {
    // Step LEDs (0-15) show selected MIDI output
    for (int i = 0; i < 16; ++i) {
        bool isSelected = (i == _selectedOutput);
        leds.set(MatrixMap::fromStep(i), false, isSelected);  // Selected = green
    }
}

static const ContextMenuModel::Item ccMapContextItems[] = {
    { "SEL MAP" },
    { "CLR MAP" },
};

void MidiOutputPage::keyPress(KeyPressEvent &event) {
    const auto &key = event.key();

    if (key.isContextMenu()) {
        showContextMenu(ContextMenu(
            ccMapContextItems, 2,
            [&] (int index) {
                if (index == 0) {
                    _manager.pages().ccMapSelect.show([this] (bool ok, int mapIndex) {
                        if (ok) {
                            auto &labels = _model.ccLabels();
                            FileManager::task([&labels, mapIndex] () {
                                return labels.loadMap(mapIndex) ? fs::OK : fs::NO_FILE;
                            }, [this] (fs::Error result) {
                                showMessage(result == fs::OK ? "CC MAP LOADED" :
                                            result == fs::LOCKED ? "SD CARD BUSY" : "LOAD FAILED");
                            });
                        }
                    });
                } else if (index == 1) {
                    if (FileManager::taskPending()) {
                        showMessage("SD CARD BUSY");
                    } else {
                        _model.ccLabels().clear();
                        showMessage("CC MAP CLEARED");
                    }
                }
            },
            [&] (int) { return true; }
        ));
        event.consume();
        return;
    }

    // Shift+Page removed - use ModulatorPage routing overlay instead

    // Step buttons (0-15) select MIDI output
    if (key.isStep() && key.step() < 16) {
        selectOutput(key.step());
        event.consume();
    }

    // F-buttons select parameter (like ModulatorPage)
    if (key.isFunction()) {
        setSelectedFunction(Function(key.function()));
        event.consume();
    }
}

void MidiOutputPage::encoder(EncoderEvent &event) {
    auto &output = _project.midiOutput().output(_selectedOutput);

    // Encoder edits selected parameter
    switch (_selectedFunction) {
    case Function::Target:
        output.target().edit(event.value(), event.pressed());
        break;
    case Function::Event:
        output.editEvent(event.value(), event.pressed());
        // When event type changes, default to first parameter
        _selectedFunction = Function::Target;
        break;
    case Function::Param1:
        if (output.isNoteEvent()) {
            output.editGateSource(event.value(), event.pressed());
        } else if (output.isControlChangeEvent()) {
            auto &labels = _model.ccLabels();
            if (labels.isLoaded()) {
                int dir = event.value() > 0 ? 1 : -1;
                output.setControlNumber(labels.nextLabeledCC(output.controlNumber(), dir));
            } else {
                output.editControlNumber(event.value(), event.pressed());
            }
        }
        break;
    case Function::Param2:
        if (output.isNoteEvent()) {
            output.editNoteSource(event.value(), event.pressed());
        } else if (output.isControlChangeEvent()) {
            output.editControlSource(event.value(), event.pressed());
        }
        break;
    case Function::Param3:
        if (output.isNoteEvent()) {
            output.editVelocitySource(event.value(), event.pressed());
        }
        break;
    }
}

void MidiOutputPage::showOutput(int outputIndex) {
    _selectedOutput = outputIndex;
    _selectedFunction = Function::Target;
}

void MidiOutputPage::selectOutput(int outputIndex) {
    outputIndex = clamp(outputIndex, 0, CONFIG_MIDI_OUTPUT_COUNT - 1);
    if (outputIndex != _selectedOutput) {
        showOutput(outputIndex);
    }
}

void MidiOutputPage::applyComprehensivePreset() {
    // Simplified MIDI preset:
    // OUT 1-8: Target MIDI 1-8, Gate T9-T16, Note mode, Velocity 127
    // OUT 9-16: Leave untouched

    // Suspend engine to safely modify MIDI outputs
    _engine.suspend();

    // Configure outputs 1-8: Tracks 9-16 as Note
    for (int i = 0; i < 8; ++i) {
        auto &output = _project.midiOutput().output(i);

        // Set event to Note (force=true to ensure clean reset)
        output.setEvent(MidiOutput::Output::Event::Note, true);

        // Set sources to tracks 9-16 (indices 8-15)
        int trackIndex = i + 8;
        output.setGateSource(MidiOutput::Output::GateSource(
            int(MidiOutput::Output::GateSource::FirstTrack) + trackIndex));
        output.setNoteSource(MidiOutput::Output::NoteSource(
            int(MidiOutput::Output::NoteSource::FirstTrack) + trackIndex));

        // Set velocity to fixed 127
        output.setVelocitySource(MidiOutput::Output::VelocitySource(
            int(MidiOutput::Output::VelocitySource::FirstVelocity) + 127));

        // Set target to MIDI port, channel 1-8 (index 0-7)
        output.target().setPort(Types::MidiPort::Midi);
        output.target().setChannel(i);
    }

    // Resume engine after modifications
    _engine.resume();

    showMessage("Preset: T9-16>MIDI1-8 Note", 2500);
}

void MidiOutputPage::setSelectedFunction(Function function) {
    auto &output = _project.midiOutput().output(_selectedOutput);

    // Don't allow selecting unavailable functions
    if (function == Function::Param1 && !output.isNoteEvent() && !output.isControlChangeEvent()) {
        return;
    }
    if (function == Function::Param2 && !output.isNoteEvent() && !output.isControlChangeEvent()) {
        return;
    }
    if (function == Function::Param3 && !output.isNoteEvent()) {
        return;
    }

    _selectedFunction = function;
}
