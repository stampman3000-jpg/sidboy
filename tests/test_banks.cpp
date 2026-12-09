// SPDX-License-Identifier: GPL-3.0-only
#include "bank_loader.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace {

void require(bool ok, const char* msg)
{
    if (ok) return;
    std::fprintf(stderr, "FAIL: %s\n", msg);
    std::exit(1);
}

void mkdir_p(const std::string& path)
{
    std::string cur;
    for (size_t i = 0; i < path.size(); ++i) {
        cur.push_back(path[i]);
        if (path[i] == '/' && cur.size() > 1)
            ::mkdir(cur.c_str(), 0755);
    }
    ::mkdir(cur.c_str(), 0755);
}

void write_text(const std::string& path, const std::string& body)
{
    std::ofstream f(path, std::ios::out | std::ios::binary);
    require(bool(f), "failed to write test fixture file");
    f << body;
}

std::vector<sidboy::BankParamSpec> make_specs()
{
    return {
        {"volume", 0.0f, 1.0f, 0.75f, true},
        {"chip", 0.0f, 1.0f, 0.0f, true},
        {"cutoff", 0.0f, 2047.0f, 1450.0f, true},
        {"resonance", 0.0f, 15.0f, 4.0f, true},
        {"v1_tri", 0.0f, 1.0f, 0.0f, true},
    };
}

} // namespace

int main()
{
    // 1. Drive root derivation
    require(sidboy::SidboyBankLoader::driveRootFromPluginFolder(
                "/sdcard/VST2 Plugins/Stampman3000 - VST - Sidboy") == "/sdcard",
            "driveRootFromPluginFolder failed for /sdcard/VST2 Plugins");
    require(sidboy::SidboyBankLoader::driveRootFromPluginFolder(
                "/nvme/Plugins/Stampman3000 - VST - Sidboy") == "/nvme",
            "driveRootFromPluginFolder failed for /nvme/Plugins");

    // 2. Category normalization and label formatting (<= 23 chars, Playful -> Misc)
    {
        sidboy::ExpansionPreset p1{"Bouncy Arp", "Playful", {}};
        require(sidboy::SidboyBankLoader::formatProgramLabel(p1) == "Misc: Bouncy Arp",
                "Playful should map to Misc");

        sidboy::ExpansionPreset p2{"Very Long Preset Name Here", "Experiment", {}};
        const std::string lbl = sidboy::SidboyBankLoader::formatProgramLabel(p2);
        require(lbl.size() <= 23, "formatted label exceeded 23 chars");
        require(lbl.rfind("Exp: ", 0) == 0, "long category should abbreviate to 3 chars");

        sidboy::ExpansionPreset p3{"Triangle Sub", "Bass", {}};
        require(sidboy::SidboyBankLoader::formatProgramLabel(p3) == "Bass: Triangle Sub",
                "short category should stay intact");
    }

    // 3. Scan standard locations with temporary directory layout
    const std::string root = "/tmp/sidboy_bank_test_" + std::to_string(::getpid());
    const std::string pluginDir = root + "/VST2 Plugins/Stampman3000 - VST - Sidboy";
    mkdir_p(pluginDir + "/Content/banks");
    mkdir_p(pluginDir + "/banks");
    mkdir_p(root + "/MPC Documents/Sidboy Banks");

    // Pack 1 in Content/banks: candidates format (no pick flags -> load all), includes Playful + clamping
    write_text(pluginDir + "/Content/banks/pack_a.json", R"({
        "title": "Pocket Techno",
        "base": { "volume": 0.5, "chip": 1, "cutoff": 1200 },
        "candidates": [
            { "name": "Triangle Sub", "category": "Bass", "params": { "v1_tri": 1, "cutoff": 1785, "unknown_key": 99 } },
            { "name": "Toy Pluck", "category": "Playful", "params": { "resonance": 99, "volume": -2.0 } }
        ]
    })");

    // Pack 2 in <drive>/MPC Documents/Sidboy Banks: presets format with pick:false skipped
    write_text(root + "/MPC Documents/Sidboy Banks/pack_b.json", R"({
        "pack": "Extra Bank",
        "presets": [
            { "name": "Kept Lead", "category": "Lead", "params": { "cutoff": 900 } },
            { "name": "Skipped Lead", "category": "Lead", "pick": false, "params": { "cutoff": 400 } }
        ]
    })");

    // Pack 3 in <plugin>/banks: candidates with selective pick:true
    write_text(pluginDir + "/banks/pack_c.json", R"({
        "title": "Picked Only",
        "candidates": [
            { "name": "Yes Pad", "category": "Pad", "pick": true, "params": { "cutoff": 1100 } },
            { "name": "No Pad", "category": "Pad", "params": { "cutoff": 500 } }
        ]
    })");

    sidboy::SidboyBankLoader loader(make_specs());
    loader.scanStandardLocations(pluginDir);

    require(loader.banks().size() == 3, "expected 3 banks across standard locations");

    // Verify Pocket Techno bank
    const auto& b0 = loader.banks()[0];
    require(b0.name == "Pocket Techno", "bank 0 title mismatch");
    require(b0.presets.size() == 2, "bank 0 expected 2 presets");
    require(b0.presets[0].name == "Triangle Sub" && b0.presets[0].category == "Bass",
            "preset 0 name/category mismatch");
    require(std::fabs(b0.presets[0].values[0] - 0.5f) < 1e-5f, "base volume not applied");
    require(std::fabs(b0.presets[0].values[1] - 1.0f) < 1e-5f, "base chip not applied");
    require(std::fabs(b0.presets[0].values[2] - 1785.0f) < 1e-3f, "preset cutoff override not applied");
    require(std::fabs(b0.presets[0].values[4] - 1.0f) < 1e-5f, "preset v1_tri not applied");

    require(b0.presets[1].category == "Misc", "Playful category was not normalized to Misc");
    require(std::fabs(b0.presets[1].values[3] - 15.0f) < 1e-5f, "resonance not clamped to max");
    require(std::fabs(b0.presets[1].values[0] - 0.0f) < 1e-5f, "volume not clamped to min");

    // Verify Picked Only bank
    const auto& b1 = loader.banks()[1];
    require(b1.name == "Picked Only" && b1.presets.size() == 1 && b1.presets[0].name == "Yes Pad",
            "selective pick:true filtering failed");

    // Verify Extra Bank from MPC Documents/Sidboy Banks
    const auto& b2 = loader.banks()[2];
    require(b2.name == "Extra Bank" && b2.presets.size() == 1 && b2.presets[0].name == "Kept Lead",
            "MPC Documents/Sidboy Banks scan or pick:false filtering failed");

    // Cleanup
    const std::string rmCmd = "rm -rf " + root;
    (void)std::system(rmCmd.c_str());

    std::puts("PASS bank loader tests (JSON packs, clamping, categories, standard locations)");
    return 0;
}
