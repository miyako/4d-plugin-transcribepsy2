#ifndef TRANSCRIBE_4DPLUGIN_H
#define TRANSCRIBE_4DPLUGIN_H

#include "4DPluginAPI.h"

// Command selectors follow the order in manifest.json. Append only.
enum {
    kLoadModel = 1,
    kUnloadModel,
    kGetModelInfo,
    kCheckModel,
    kTranscribeFile,
    kTranscribeData,
    kTranscribePCM,
    kAbort,
    kGetInfo,
    kGetLog,
};

#endif /* TRANSCRIBE_4DPLUGIN_H */
