#pragma once

#include "Key.h"

//  Project     Layout      Routing     MidiOutput  UserScale   Modulator   Overview    System
//  SequenceEdt Sequence    Track       Song        -           -           -           Monitor

namespace PageKeyMap {

    enum Page {
        Clock           = Key::Tempo,
        Pattern         = Key::Pattern,
        Performer       = Key::Performer,

        Project         = Key::Track0,
        Layout          = Key::Track1,
        Routing         = Key::Track2,
        MidiOutput      = Key::Track3,
        UserScale       = Key::Track4,
        Modulator       = Key::Track5,
        Overview        = Key::Track6,

        SequenceEdit    = Key::Step0,
        Sequence        = Key::Step1,
        Track           = Key::Step2,
        Song            = Key::Step3,
        MatrixRouter    = Key::Step4,

        System          = Key::Track7,
        Monitor         = Key::Step7,
    };

    static bool isPageKey(int code) {
        switch (code) {
        case Clock:
        case Pattern:
        case Performer:
        case Overview:

        case Project:
        case Layout:
        case Routing:
        case MidiOutput:
        case UserScale:
        case Modulator:

        case SequenceEdit:
        case Sequence:
        case Track:
        case Song:
        case MatrixRouter:

        case System:
        case Monitor:
            return true;
        default:
            break;
        }

        return false;
    }

} // namespace PageKeyMap
