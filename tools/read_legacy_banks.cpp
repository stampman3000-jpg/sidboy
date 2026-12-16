// SPDX-License-Identifier: GPL-3.0-only
#include "../src/bank_loader.h"

#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>

namespace {

void jsonString (const std::string& text)
{
    std::cout << '"';
    for (unsigned char c : text)
    {
        if (c < 32)
        {
            constexpr char hex[] = "0123456789abcdef";
            std::cout << "\\u00" << hex[c / 16] << hex[c % 16];
        }
        else
        {
            if (c == '"' || c == '\\') std::cout << '\\';
            std::cout << static_cast<char> (c);
        }
    }
    std::cout << '"';
}

} // namespace

int main (int argc, char** argv)
{
    // Read the current registry's legacy-stable ranges and defaults in host order.
    // The adapter preserves fractional inputs to integer and choice parameters:
    // the plugin rounds their plain readings, but retains the normalized float.
    std::vector<sidboy::BankParamSpec> specs;
    sidboy::BankParamSpec spec;
    while (std::cin >> spec.id >> spec.minVal >> spec.maxVal >> spec.defVal >> spec.automatable)
        specs.push_back (spec);
    if (specs.empty() || ! std::cin.eof() || argc < 2)
        return 1;

    sidboy::SidboyBankLoader loader (std::move (specs));
    for (int i = 1; i < argc; ++i)
    {
        const std::filesystem::path path(argv[i]);
        loader.scanPack(path.string(), std::filesystem::is_directory(path)
                                      ? path.filename().string() : path.stem().string());
    }

    std::cout << std::setprecision (std::numeric_limits<float>::max_digits10) << '[';
    bool first = true;
    for (const auto& bank : loader.banks())
    {
        std::vector<const sidboy::ExpansionPreset*> sorted;
        for (const auto& preset : bank.presets)
            sorted.push_back (&preset);
        std::stable_sort (sorted.begin(), sorted.end(), [] (const auto* a, const auto* b) {
            return a->category < b->category;
        });
        for (const auto* preset : sorted)
        {
            if (! first) std::cout << ',';
            first = false;
            std::cout << "{\"group\":";
            jsonString (bank.name);
            std::cout << ",\"folder\":";
            jsonString (sidboy::SidboyBankLoader::normalizeCategory(preset->category));
            std::cout << ",\"name\":";
            jsonString (preset->name);
            std::cout << ",\"values\":[";
            for (size_t i = 0; i < preset->values.size(); ++i)
            {
                if (i != 0) std::cout << ',';
                std::cout << preset->values[i];
            }
            std::cout << "]}";
        }
    }
    std::cout << "]\n";
}
