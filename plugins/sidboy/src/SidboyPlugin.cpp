// SPDX-License-Identifier: GPL-3.0-only
// MPC parameter and program shell adapted from Stampman3000's MIT-licensed OP3000.
#include "mpc_plugin.h"

#include "bank_loader.h"
#include "presets.h"
#include "synth.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sidboy {

class SidboyPlugin final : public mpc::Plugin {
public:
    SidboyPlugin() : mpc::Plugin(makeInfo())
    {
        registerAllParams();
        registerFactoryPresets();
        registerExpansionPresets();
        setProgram(0);
    }

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Sidboy";
        info.vendor = "Stampman3000";
        info.uniqueId = MPC_FOURCC('S', 'b', '0', '1');
        info.version = 101;
        info.isInstrument = true;
        info.numInputs = 0;
        info.numOutputs = 2;
        info.wantsMidi = true;
        return info;
    }

    void prepare(double rate, int) override
    {
        if (engine_ && rate == preparedRate_) return;
        engine_.reset(sid_synth_create(rate, SID_RESID_FAST));
        preparedRate_ = rate;
        paramsDirty_.store(true, std::memory_order_release);
    }

    void reset() override { resetPending_.store(true, std::memory_order_release); }

    void parameterChanged(int, float) override
    {
        paramsDirty_.store(true, std::memory_order_release);
    }

    void process(mpc::ProcessContext& ctx) override
    {
        if (!engine_) return;
        if (resetPending_.exchange(false, std::memory_order_acquire))
            sid_synth_reset(engine_.get());
        if (paramsDirty_.exchange(false, std::memory_order_acquire)) {
            Patch p;
            for (int i = 0; i < SB_PARAMS; ++i) {
                const float normalized = getNormalised(i);
                const auto& spec = param(i);
                p[i] = std::isfinite(normalized) ? spec.toPlain(normalized) : spec.def;
            }
            sid_synth_params(engine_.get(), p.data());
        }
        if (ctx.transport.tempoValid) sid_synth_tempo(engine_.get(), ctx.transport.bpm);

        float* const left = ctx.numOutputs > 0 ? ctx.outputs[0] : nullptr;
        float* const right = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        int offset = 0;
        const auto renderTo = [&](int end) {
            sid_synth_render(engine_.get(), left ? left+offset : nullptr,
                             right ? right+offset : nullptr, end-offset);
            offset = end;
        };
        for (int i = 0; i < ctx.numMidiEvents; ++i) {
            const auto& event = ctx.midi[i];
            if (event.size < 3) continue;
            renderTo(std::clamp(event.sampleOffset, offset, ctx.numFrames));
            sid_synth_midi(engine_.get(), event.data[0], event.data[1], event.data[2]);
        }
        renderTo(ctx.numFrames);
    }

    static AEffect* createVstEffect(audioMasterCallback host)
    {
        if (host && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0)
            return nullptr;
        auto* effect = mpc::detail::createEffect(new SidboyPlugin(), host);
        if (effect)
            effect->dispatcher = &dispatchHost;
        return effect;
    }

private:
    // MPC's Sounds browser sends effSetProgram right after effSetChunk when loading an .xpl preset.
    // Guard against that immediate re-pick so the loaded .xpl state is not stomped by a factory program.
    void noteChunkLoaded()
    {
        const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        lastChunkLoadMs_.store(nowMs, std::memory_order_release);
    }

    bool shouldIgnorePostChunkSetProgram() const
    {
        const int64_t t = lastChunkLoadMs_.load(std::memory_order_acquire);
        if (t <= 0) return false;
        const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        return (nowMs - t) < 500;
    }

    static VstIntPtr dispatchHost(AEffect* effect, VstInt32 opcode, VstInt32 index,
                                  VstIntPtr value, void* ptr, float opt)
    {
        auto* plugin = static_cast<SidboyPlugin*>(mpc::detail::self(effect));
        if (plugin) {
            if (opcode == effSetChunk && ptr) {
                const VstIntPtr ok = mpc::detail::dispatcher(effect, opcode, index, value, ptr, opt);
                if (ok != 0) plugin->noteChunkLoaded();
                return ok;
            }
            if (opcode == effSetProgram && plugin->shouldIgnorePostChunkSetProgram())
                return 0;
        }
        return mpc::detail::dispatcher(effect, opcode, index, value, ptr, opt);
    }
    void registerAllParams()
    {
        Patch p;
        sid_defaults(p.data());
        const auto integer = [&](const std::string& id, const char* name) {
            const int index = numParams();
            const auto& range = sid_param_ranges[index];
            addParam(mpc::intParam(id.c_str(), name, static_cast<int>(range.minimum),
                                   static_cast<int>(range.maximum), static_cast<int>(p[index])));
        };
        const auto flag = [&](const std::string& id, const char* name) {
            addParam(mpc::boolParam(id.c_str(), name, p[numParams()] != 0));
        };
        const auto options = [&](const std::string& id, const char* name, std::vector<std::string> labels) {
            addParam(mpc::choiceParam(id.c_str(), name, std::move(labels), static_cast<int>(p[numParams()])));
        };
        const auto slider = [&](const std::string& id, const char* name, const char* unit,
                                int decimals = 2) {
            const int index = numParams();
            const auto& range = sid_param_ranges[index];
            auto param = mpc::floatParam(id.c_str(), name, range.minimum, range.maximum, p[index], unit);
            param.decimals = decimals;
            addParam(param);
        };
        slider("volume", "Level", "");
        options("chip", "SID", {"6581", "8580"});
        options("voice_mode", "Voice Mode", {"Mono", "Legato", "Poly"});
        integer("control_hz", "Control Hz");
        integer("cutoff", "Cutoff");
        integer("resonance", "Resonance");
        flag("low_pass", "Low Pass");
        flag("band_pass", "Band Pass");
        flag("high_pass", "High Pass");
        flag("route1", "Voice 1");
        flag("route2", "Voice 2");
        flag("route3", "Voice 3");

        for (int i = 1; i <= 3; ++i) {
            const std::string v = "v" + std::to_string(i) + "_";
            const std::string voice = " " + std::to_string(i);
            const auto label = [&](const char* name) { return name + voice; };
            flag(v+"tri", label("Triangle").c_str());
            flag(v+"saw", label("Saw").c_str());
            flag(v+"pulse", label("Pulse").c_str());
            flag(v+"noise", label("Noise").c_str());
            integer(v+"width", label("Pulse Width").c_str());
            integer(v+"attack", label("Attack").c_str());
            integer(v+"decay", label("Decay").c_str());
            integer(v+"sustain", label("Sustain").c_str());
            integer(v+"release", label("Release").c_str());
            flag(v+"ring", label("Ring").c_str());
            flag(v+"sync", label("Sync").c_str());
            integer(v+"tune", label("Transpose").c_str());
            integer(v+"fine", label("Fine").c_str());
        }
        const std::vector<std::string> beats{"1 bar", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
        auto lfoSync = beats;
        lfoSync.insert(lfoSync.begin(), "Free");
        for (int i = 1; i <= 2; ++i) {
            const std::string l = "lfo" + std::to_string(i) + "_";
            options(l+"wave", ("Shape " + std::to_string(i)).c_str(), {"Tri", "Saw", "Square", "S&H"});
            slider(l+"hz", ("Rate " + std::to_string(i)).c_str(), "Hz");
            options(l+"sync", ("Tempo " + std::to_string(i)).c_str(), lfoSync);
        }
        slider("env_a", "Attack", "ms", 0);
        slider("env_d", "Decay", "ms", 0);
        slider("env_s", "Sustain", "");
        slider("env_r", "Release", "ms", 0);
        for (int i = 1; i <= 4; ++i) {
            const std::string m = "mod" + std::to_string(i) + "_";
            options(m+"source", ("Source " + std::to_string(i)).c_str(), {"Off", "LFO 1", "LFO 2", "Env"});
            options(m+"dest", ("Target " + std::to_string(i)).c_str(), {"Cutoff", "Resonance", "Width 1", "Width 2", "Width 3",
                                       "Pitch 1", "Pitch 2", "Pitch 3", "Level"});
            slider(m+"amount", ("Depth " + std::to_string(i)).c_str(), "");
        }
        options("arp", "Pattern", {"Off", "Up", "Down", "Up-Down", "Random", "Chip Chord"});
        options("division", "Division", beats);
        integer("octaves", "Octaves");
        slider("gate", "Gate", "");
        integer("chip_hz", "Step Hz");
        integer("chip_step2", "Step 2");
        integer("chip_step3", "Step 3");
        options("play_filter", "Filter Mode", {"Patch", "LP", "BP", "HP"});
        integer("play_pw", "PW Offset");
        integer("play_attack", "Env Attack");
        integer("play_decay", "Env Decay");
        integer("play_sustain", "Env Sustain");
        integer("play_release", "Env Release");
        slider("play_grit", "Grit", "");
        integer("play_detune", "Detune");
        slider("play_pwm", "PWM Depth", "");
        slider("play_lfo_filt", "LFO Filter", "");
        slider("play_vibrato", "Vibrato", "");
        slider("play_filt_env", "Filter Env", "");
    }

    void registerFactoryPresets()
    {
        for (const auto& program : factory_presets())
            addProgram(program.name, {program.values.begin(), program.values.end()});
    }

    void registerExpansionPresets()
    {
        std::vector<BankParamSpec> specs;
        specs.reserve(numParams());
        for (int i = 0; i < numParams(); ++i) {
            const auto& p = param(i);
            specs.push_back({p.id, p.min, p.max, p.def, p.automatable});
        }

        SidboyBankLoader loader(std::move(specs));
        loader.scanStandardLocations(mpc::detail::computePluginFolder());

        for (const auto& bank : loader.banks()) {
            std::vector<const ExpansionPreset*> sorted;
            sorted.reserve(bank.presets.size());
            for (const auto& bp : bank.presets) sorted.push_back(&bp);
            std::stable_sort(sorted.begin(), sorted.end(),
                             [](const ExpansionPreset* a, const ExpansionPreset* b) {
                                 return a->category < b->category;
                             });
            for (const ExpansionPreset* bp : sorted)
                addProgram(SidboyBankLoader::formatProgramLabel(*bp).c_str(), bp->values);
        }
    }

    std::unique_ptr<SidSynth, decltype(&sid_synth_destroy)> engine_{nullptr, sid_synth_destroy};
    std::atomic<bool> paramsDirty_{true};
    std::atomic<bool> resetPending_{false};
    std::atomic<int64_t> lastChunkLoadMs_{0};
    double preparedRate_ = 0;
};

} // namespace sidboy

extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    return sidboy::SidboyPlugin::createVstEffect(host);
}

#if defined(__APPLE__)
extern "C" MPC_EXPORT AEffect* main_macho(audioMasterCallback host)
{
    return VSTPluginMain(host);
}
#endif
