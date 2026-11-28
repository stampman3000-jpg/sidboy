// SPDX-License-Identifier: GPL-3.0-only
#include "mpc_vst2_abi.h"
#include "synth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>

namespace {
constexpr int frames = 256;
constexpr int sample_rate = 44100;

void require(bool ok, const char *message)
{
    if (ok) return;
    std::fprintf(stderr, "%s\n", message);
    std::exit(1);
}

VstIntPtr host(AEffect *, VstInt32 opcode, VstInt32, VstIntPtr, void *, float)
{
    static const auto time = [] {
        VstTimeInfo result{};
        result.sampleRate = sample_rate;
        result.tempo = 122;
        result.flags = kVstTempoValid | kVstTransportPlaying;
        return result;
    }();
    if (opcode == audioMasterVersion) return 2400;
    if (opcode == audioMasterGetTime) return reinterpret_cast<VstIntPtr>(&time);
    return 0;
}

struct Session {
    AEffect& plugin;
    std::array<float, frames> left{}, right{};

    VstIntPtr dispatch(int op, int index = 0, VstIntPtr value = 0, void *data = nullptr, float opt = 0)
    { return plugin.dispatcher(&plugin, op, index, value, data, opt); }

    void param(int index, float normalized) { plugin.setParameter(&plugin, index, normalized); }

    void note(int key, int velocity, int offset)
    {
        VstMidiEvent midi{};
        midi.type = kVstMidiType;
        midi.byteSize = sizeof(midi);
        midi.deltaFrames = offset;
        midi.midiData[0] = char(0x90);
        midi.midiData[1] = char(key);
        midi.midiData[2] = char(velocity);
        VstEvents events{};
        events.numEvents = 1;
        events.events[0] = reinterpret_cast<VstEvent *>(&midi);
        dispatch(effProcessEvents, 0, 0, &events);
    }

    void process()
    {
        float *outputs[]{left.data(), right.data()};
        plugin.processReplacing(&plugin, nullptr, outputs, frames);
    }
};

void presets(Session& host)
{
    host.dispatch(effSetProgram, 0, 0);
    host.dispatch(effMainsChanged, 0, 1);
    host.process();
    for (int i = 0; i < host.plugin.numPrograms; ++i) {
        char name[32]{};
        require(host.dispatch(effGetProgramNameIndexed, i, 0, name) && name[0],
                "factory program missing");
        host.dispatch(effSetProgram, 0, i);
        host.note(48, 100, 80);
        host.note(55, 100, 80);
        host.note(60, 100, 80);
        double motion = 0;
        for (int block = 0; block < 110; ++block) {
            host.process();
            require(host.left == host.right, "SID mono was not duplicated to stereo");
            for (int n = 1; n < frames; ++n) {
                const float sample = host.left[n];
                require(std::isfinite(sample) && std::abs(sample) <= 1, "invalid PCM in preset");
                motion += std::abs(sample - host.left[n - 1]);
            }
        }
        if (motion < .30) std::fprintf(stderr, "%s motion %.5f\n", name, motion);
        require(motion >= .30, "factory program produced no audible movement");
        std::printf("PASS program %2d %s\n", i+1, name);
        host.note(48, 0, 32);
        host.note(55, 0, 32);
        host.note(60, 0, 32);
        host.process();
        host.dispatch(effMainsChanged, 0, 0);
        host.dispatch(effMainsChanged, 0, 1);
    }
}

void timing(Session& session, int voices, bool stress, bool model8580)
{
    session.dispatch(effSetProgram, 0, 1);
    session.param(SB_MODEL, model8580 ? 1.0f : 0.0f);
    session.param(SB_TICK, stress ? 1.0f : 0.0f);
    if (stress) {
        for (int slot = 0; slot < 4; ++slot) {
            const int parameter = SB_MOD1 + 3*slot;
            session.param(parameter, float(1+slot%3)/3.0f);
            session.param(parameter+1, float(slot)/(SB_DESTS-1));
            session.param(parameter+2, .82f);
        }
        session.param(int(SB_VOICE1) + SB_PULSE, 1);
        session.param(int(SB_VOICE2) + SB_PULSE, 1);
        session.param(int(SB_VOICE3) + SB_SAW, 1);
    }
    for (int i = 0; i < voices; ++i) session.note(48+5*i, 100, i*16);
    for (int i = 0; i < 96; ++i) session.process();
    std::array<double, 320> ms{};
    for (int i = 0; i < int(ms.size()); ++i) {
        if (stress) session.param(SB_CUTOFF, .32f + (i%64)/128.0f);
        const auto start = std::chrono::steady_clock::now();
        session.process();
        ms[i] = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    std::sort(ms.begin(), ms.end());
    std::printf("VST %d %d voices %d Hz median %.4f ms p99 %.4f ms max %.4f ms\n",
                model8580 ? 8580 : 6581, voices, stress ? 1000 : 50,
                ms[ms.size()/2], ms[ms.size()*99/100], ms.back());
    for (int i = 0; i < voices; ++i) session.note(48+5*i, 0, 0);
    session.process();
    session.dispatch(effMainsChanged, 0, 0);
    session.dispatch(effMainsChanged, 0, 1);
}
} // namespace

int main(int argc, char **argv)
{
    require(argc == 2, "usage: test_plugin <VST2 dylib or so>");
    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        std::fprintf(stderr, "%s\n", dlerror());
        return 1;
    }
    using Entry = AEffect *(*)(audioMasterCallback);
    const auto entry = reinterpret_cast<Entry>(dlsym(library, "VSTPluginMain"));
    require(entry != nullptr, "missing VST plugin entry");
    AEffect *plugin = entry(host);
    require(plugin && plugin->uniqueID == 0x53623031 && plugin->numParams == SB_PARAMS &&
            plugin->numPrograms == 16 && plugin->numOutputs == 2, "unexpected Sidboy ABI");
    Session session{*plugin};
    session.dispatch(effSetSampleRate, 0, 0, nullptr, sample_rate);
    session.dispatch(effSetBlockSize, 0, frames);
    session.dispatch(effOpen);
    presets(session);
    timing(session, 0, false, false);
    timing(session, 1, false, false);
    timing(session, 3, false, false);
    timing(session, 3, true, false);
    timing(session, 3, true, true);
    session.dispatch(effClose);
    dlclose(library);
}
