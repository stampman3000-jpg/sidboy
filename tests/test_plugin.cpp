// SPDX-License-Identifier: GPL-3.0-only
#include "mpc_vst2_abi.h"
#include "synth.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <thread>
#include <vector>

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

void backward_compat(AEffect *(*entry)(audioMasterCallback), Session& session)
{
    // Verify original parameter indices 0..79 stayed intact and new Play params sit at 80..SB_PARAMS-1.
    auto param_name = [&](int idx) {
        char buf[64]{};
        session.dispatch(effGetParamName, idx, 0, buf);
        return std::string(buf);
    };
    require(param_name(SB_VOLUME) == "Level", "SB_VOLUME name/index changed");
    require(param_name(SB_CUTOFF) == "Cutoff", "SB_CUTOFF name/index changed");
    require(param_name(SB_DIV) == "Division", "SB_DIV name/index changed");
    require(param_name(SB_STEP3) == "Step 3", "SB_STEP3 name/index changed");
    require(param_name(SB_PLAY_FILTER) == "Filter Mode", "SB_PLAY_FILTER name/index mismatch");

    // Every factory preset must keep all new Play macros at their neutral default.
    const std::array<float, SB_PARAMS - SB_PLAY_FILTER> expected_norm = {
        0.0f, // SB_PLAY_FILTER: Patch (0 of 0..3)
        0.5f, // SB_PLAY_PW: 0 of -100..100
        0.5f, // SB_PLAY_ATTACK: 0 of -15..15
        0.5f, // SB_PLAY_DECAY: 0 of -15..15
        0.5f, // SB_PLAY_SUSTAIN: 0 of -15..15
        0.5f, // SB_PLAY_RELEASE: 0 of -15..15
        0.0f, // SB_PLAY_GRIT: 0 of 0..1
        0.0f, // SB_PLAY_DETUNE: 0 of 0..50
        0.0f, // SB_PLAY_PWM: 0 of 0..1
        0.0f, // SB_PLAY_LFO_FILT: 0 of 0..1
        0.0f, // SB_PLAY_VIBRATO: 0 of 0..1
        0.5f, // SB_PLAY_FILT_ENV: 0 of -1..1
    };
    auto param_display = [&](int idx) {
        char buf[64]{};
        session.dispatch(effGetParamDisplay, idx, 0, buf);
        return std::string(buf);
    };
    const int factory_count = std::min<int>(session.plugin.numPrograms, 32);
    for (int prog = 0; prog < factory_count; ++prog) {
        session.dispatch(effSetProgram, 0, prog);
        require(param_display(SB_PLAY_FILTER) == "Patch", "factory preset Filter Mode is not Patch");
        for (int i = SB_PLAY_FILTER; i < SB_PARAMS; ++i) {
            const float got = session.plugin.getParameter(&session.plugin, i);
            require(std::fabs(got - expected_norm[i - SB_PLAY_FILTER]) < 1e-4f,
                    "factory preset has non-neutral Play parameter");
        }
    }

    // Build a legacy v2 "MPCP" chunk containing only pre-rework param IDs (no play_* entries),
    // load it into a fresh instance, and verify exact parameter + audio parity with a fresh startup instance.
    session.dispatch(effSetProgram, 0, 2); // Legacy program selection is harmless
    void *chunk_ptr = nullptr;
    const VstIntPtr full_size = session.dispatch(effGetChunk, 0, 0, &chunk_ptr);
    require(chunk_ptr != nullptr && full_size > 16, "effGetChunk failed");
    const auto *src = static_cast<const uint8_t *>(chunk_ptr);

    std::vector<uint8_t> legacy;
    auto put_u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) legacy.push_back(uint8_t(v >> (8 * i)));
    };
    auto get_u32 = [&](size_t off) {
        uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= uint32_t(src[off + i]) << (8 * i);
        return v;
    };
    require(std::memcmp(src, "MPCP", 4) == 0, "unexpected chunk magic");
    const uint32_t version = get_u32(4);
    const uint32_t total = get_u32(8);
    require(version == 2 && total == SB_PARAMS, "unexpected chunk header");
    const uint32_t legacy_count = SB_PLAY_FILTER;
    legacy.insert(legacy.end(), src, src + 8);
    put_u32(legacy_count);
    size_t pos = 12;
    for (uint32_t k = 0; k < legacy_count; ++k) {
        const size_t entry_len = 1u + src[pos] + 8u;
        legacy.insert(legacy.end(), src + pos, src + pos + entry_len);
        pos += entry_len;
    }
    put_u32(0); // extraLen = 0

    auto make_fresh = [&]() -> AEffect * {
        AEffect *inst = entry(host);
        require(inst != nullptr, "fresh plugin creation failed");
        inst->dispatcher(inst, effSetSampleRate, 0, 0, nullptr, sample_rate);
        inst->dispatcher(inst, effSetBlockSize, 0, frames, nullptr, 0);
        inst->dispatcher(inst, effOpen, 0, 0, nullptr, 0);
        return inst;
    };

    AEffect *ref_inst = make_fresh();
    Session ref_s{*ref_inst};
    ref_s.dispatch(effSetProgram, 0, 2);
    ref_s.dispatch(effMainsChanged, 0, 1);
    ref_s.note(48, 100, 0);
    std::vector<float> ref_audio;
    for (int b = 0; b < 16; ++b) {
        ref_s.process();
        ref_audio.insert(ref_audio.end(), ref_s.left.begin(), ref_s.left.end());
    }

    AEffect *leg_inst = make_fresh();
    Session leg_s{*leg_inst};
    const VstIntPtr loaded = leg_s.dispatch(effSetChunk, 0, VstIntPtr(legacy.size()), legacy.data());
    require(loaded == 1, "legacy 80-param chunk failed to load");
    for (int i = 0; i < SB_PARAMS; ++i) {
        const float a = ref_inst->getParameter(ref_inst, i);
        const float b = leg_inst->getParameter(leg_inst, i);
        require(std::fabs(a - b) < 1e-5f, "legacy chunk param mismatch");
    }
    leg_s.dispatch(effMainsChanged, 0, 1);
    leg_s.note(48, 100, 0);
    std::vector<float> loaded_audio;
    for (int b = 0; b < 16; ++b) {
        leg_s.process();
        loaded_audio.insert(loaded_audio.end(), leg_s.left.begin(), leg_s.left.end());
    }
    ref_s.dispatch(effClose);
    leg_s.dispatch(effClose);
    require(ref_audio == loaded_audio, "legacy chunk audio differed from current preset audio");
    std::puts("PASS backward compatibility and neutral Play defaults");
}

void post_chunk_guard(AEffect *(*entry)(audioMasterCallback))
{
    auto make_fresh = [&]() -> AEffect * {
        AEffect *inst = entry(host);
        require(inst != nullptr, "fresh plugin creation failed for chunk guard test");
        inst->dispatcher(inst, effSetSampleRate, 0, 0, nullptr, sample_rate);
        inst->dispatcher(inst, effSetBlockSize, 0, frames, nullptr, 0);
        inst->dispatcher(inst, effOpen, 0, 0, nullptr, 0);
        return inst;
    };

    AEffect *src_inst = make_fresh();
    Session src_s{*src_inst};
    src_s.dispatch(effSetProgram, 0, 2); // Legacy program selection is harmless
    src_s.param(SB_CUTOFF, 0.25f);
    const float saved_cutoff = src_inst->getParameter(src_inst, SB_CUTOFF);

    void *chunk_ptr = nullptr;
    const VstIntPtr chunk_size = src_s.dispatch(effGetChunk, 0, 0, &chunk_ptr);
    require(chunk_ptr != nullptr && chunk_size > 16, "effGetChunk failed in chunk guard test");
    std::vector<uint8_t> chunk(static_cast<const uint8_t *>(chunk_ptr),
                               static_cast<const uint8_t *>(chunk_ptr) + chunk_size);
    src_s.dispatch(effClose);

    AEffect *dst_inst = make_fresh();
    Session dst_s{*dst_inst};
    require(dst_s.dispatch(effSetChunk, 0, VstIntPtr(chunk.size()), chunk.data()) == 1,
            "effSetChunk failed in chunk guard test");

    // Immediate effSetProgram within 500 ms must be ignored so Sounds browser doesn't stomp state.
    dst_s.dispatch(effSetProgram, 0, 0);
    const float after_immediate = dst_inst->getParameter(dst_inst, SB_CUTOFF);
    require(std::fabs(after_immediate - saved_cutoff) < 1e-5f,
            "immediate effSetProgram stomped effSetChunk state");

    // The removed built-in bank cannot overwrite a saved chunk at any time.
    std::this_thread::sleep_for(std::chrono::milliseconds(550));
    dst_s.dispatch(effSetProgram, 0, 0);
    const float after_wait = dst_inst->getParameter(dst_inst, SB_CUTOFF);
    require(std::fabs(after_wait - saved_cutoff) < 1e-5f,
            "delayed effSetProgram stomped restored state");

    dst_s.dispatch(effClose);
    std::puts("PASS immediate and delayed effSetProgram preserve restored state");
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
            plugin->numPrograms == 1 && plugin->numOutputs == 2, "unexpected Sidboy ABI");
    Session session{*plugin};
    session.dispatch(effSetSampleRate, 0, 0, nullptr, sample_rate);
    session.dispatch(effSetBlockSize, 0, frames);
    session.dispatch(effOpen);
    presets(session);
    backward_compat(entry, session);
    post_chunk_guard(entry);
    timing(session, 0, false, false);
    timing(session, 1, false, false);
    timing(session, 3, false, false);
    timing(session, 3, true, false);
    timing(session, 3, true, true);
    session.dispatch(effClose);
    dlclose(library);
}
