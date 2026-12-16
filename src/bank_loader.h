// SPDX-License-Identifier: GPL-3.0-only
// Self-contained JSON expansion bank loader for Sidboy.
// Adapted from Stampman3000's MIT-licensed OP3000 bank loader.
// Scans <plugin folder>/Content/banks/, <plugin folder>/banks/, and
// <drive>/MPC Documents/Sidboy Banks/ using POSIX dirent/stat (GLIBC-2.27 safe,
// zero external dependencies, never called on the audio thread).
//
// Supported expansion formats:
//   1. Pack JSON file:   { "title"|"pack": "Pocket Techno", "base": {...},
//                          "presets"|"candidates": [ { "name", "category", "pick", "params" } ] }
//   2. Single-preset JSON or folder of JSONs: <PackName>/*.json or <PackName>/<Category>/*.json
#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include <dirent.h>
#include <sys/stat.h>

namespace sidboy {

namespace mini_json {

struct Value {
    enum Type { Null, Bool, Number, String, Array, Object };
    Type type = Null;
    bool b = false;
    double num = 0.0;
    std::string str;
    std::vector<Value> arr;
    std::map<std::string, Value> obj;

    const Value* get(const std::string& k) const
    {
        if (type != Object) return nullptr;
        auto it = obj.find(k);
        return it == obj.end() ? nullptr : &it->second;
    }

    std::string strOr(const std::string& k, const std::string& def = "") const
    {
        const Value* v = get(k);
        return (v && v->type == String) ? v->str : def;
    }
};

class Parser {
public:
    explicit Parser(const std::string& src) : s_(src) {}

    bool parse(Value& out)
    {
        skipWs();
        if (!parseVal(out, 0)) return false;
        skipWs();
        return pos_ == s_.size();
    }

private:
    void skipWs()
    {
        while (pos_ < s_.size() &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n'))
            ++pos_;
    }

    bool parseVal(Value& out, int depth)
    {
        if (depth > 32 || pos_ >= s_.size()) return false;
        skipWs();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == '{') return parseObj(out, depth + 1);
        if (c == '[') return parseArr(out, depth + 1);
        if (c == '"') { out.type = Value::String; return parseStr(out.str); }
        if (c == 't' && s_.compare(pos_, 4, "true") == 0)  { pos_ += 4; out.type = Value::Bool; out.b = true; return true; }
        if (c == 'f' && s_.compare(pos_, 5, "false") == 0) { pos_ += 5; out.type = Value::Bool; out.b = false; return true; }
        if (c == 'n' && s_.compare(pos_, 4, "null") == 0)  { pos_ += 4; out.type = Value::Null; return true; }
        if (c == '-' || (c >= '0' && c <= '9')) return parseNum(out);
        return false;
    }

    bool parseStr(std::string& out)
    {
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char e = s_[pos_++];
                switch (e) {
                    case '"': case '\\': case '/': out.push_back(e); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (pos_ + 4 > s_.size()) return false;
                        {
                            unsigned cp = 0;
                            for (int i = 0; i < 4; ++i) {
                                char h = s_[pos_++];
                                cp <<= 4;
                                if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                                else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                                else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                                else return false;
                            }
                            if (cp >= 32 && cp < 127) out.push_back((char)cp);
                            else out.push_back(' ');
                        }
                        break;
                    default: return false;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool parseNum(Value& out)
    {
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        const double v = std::strtod(start, &end);
        if (end == start) return false;
        pos_ = (size_t)(end - s_.c_str());
        out.type = Value::Number;
        out.num = v;
        return true;
    }

    bool parseArr(Value& out, int depth)
    {
        ++pos_;
        out.type = Value::Array;
        out.arr.clear();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
        while (pos_ < s_.size()) {
            Value elem;
            if (!parseVal(elem, depth)) return false;
            out.arr.push_back(std::move(elem));
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
            return false;
        }
        return false;
    }

    bool parseObj(Value& out, int depth)
    {
        ++pos_;
        out.type = Value::Object;
        out.obj.clear();
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
        while (pos_ < s_.size()) {
            skipWs();
            std::string key;
            if (!parseStr(key)) return false;
            skipWs();
            if (pos_ >= s_.size() || s_[pos_] != ':') return false;
            ++pos_;
            Value val;
            if (!parseVal(val, depth)) return false;
            out.obj[std::move(key)] = std::move(val);
            skipWs();
            if (pos_ < s_.size() && s_[pos_] == ',') { ++pos_; continue; }
            if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
            return false;
        }
        return false;
    }

    const std::string& s_;
    size_t pos_ = 0;
};

} // namespace mini_json

struct BankParamSpec {
    std::string id;
    float minVal = 0.0f;
    float maxVal = 1.0f;
    float defVal = 0.0f;
    bool automatable = true;
};

struct ExpansionPreset {
    std::string name;
    std::string category;
    std::vector<float> values;
};

struct ExpansionBank {
    std::string name;
    std::vector<ExpansionPreset> presets;
};

class SidboyBankLoader {
public:
    explicit SidboyBankLoader(std::vector<BankParamSpec> specs)
        : specs_(std::move(specs))
    {
        for (size_t i = 0; i < specs_.size(); ++i)
            idMap_[specs_[i].id] = (int)i;
    }

    void scanStandardLocations(const std::string& pluginFolder)
    {
        if (!pluginFolder.empty()) {
            scanBanksDir(pluginFolder + "/Content/banks");
            scanBanksDir(pluginFolder + "/banks");

            const std::string driveRoot = driveRootFromPluginFolder(pluginFolder);
            if (!driveRoot.empty()) {
                scanBanksDir(driveRoot + "/MPC Documents/Sidboy Banks");
                scanBanksDir(driveRoot + "/MPC Documents/Plugin Presets/Instruments/Stampman3000 - VST - Sidboy");
            }
        }
        scanBanksDir("/sdcard/MPC Documents/Sidboy Banks");
        scanBanksDir("/nvme/MPC Documents/Sidboy Banks");
    }

    void scanBanksDir(const std::string& dir)
    {
        if (dir.empty() || !visitedDirs_.insert(dir).second) return;
        if (!isDirectory(dir)) return;

        std::vector<std::string> entries = listDirSorted(dir);
        std::vector<ExpansionPreset> loosePresets;

        for (const auto& entry : entries) {
            if (entry.empty() || entry[0] == '.') continue;
            const std::string full = dir + "/" + entry;

            if (isDirectory(full)) {
                ExpansionBank bank;
                bank.name = cleanBankName(entry);
                loadBankFolder(full, "", bank);
                if (!bank.presets.empty())
                    mergeOrAddBank(std::move(bank));
            } else if (hasJsonExt(entry)) {
                loadJsonFile(full, cleanBankName(stripExt(entry)), "", loosePresets);
            }
        }

        if (!loosePresets.empty()) {
            ExpansionBank userBank;
            userBank.name = "User";
            userBank.presets = std::move(loosePresets);
            mergeOrAddBank(std::move(userBank));
        }
    }

    void scanPack(const std::string& path, const std::string& name)
    {
        ExpansionBank bank{name, {}};
        if (isDirectory(path))
            loadBankFolder(path, "", bank, true);
        else if (hasJsonExt(path))
            loadJsonFile(path, name, "", bank.presets);
        if (!bank.presets.empty()) mergeOrAddBank(std::move(bank));
    }

    const std::vector<ExpansionBank>& banks() const { return banks_; }

    static std::string normalizeCategory(const std::string& raw)
    {
        if (raw == "Playful" || raw == "playful") return "Misc";
        return raw;
    }

    // Format label for MPC's 24-char VST program name: "Cat: Name" (trimmed to 23 chars).
    static std::string formatProgramLabel(const ExpansionPreset& p)
    {
        std::string label = p.name;
        const std::string normCat = normalizeCategory(p.category);
        if (!normCat.empty() && normCat != "User") {
            std::string cat = normCat;
            if (cat.size() + 2 + p.name.size() > 23 && cat.size() > 3)
                cat = cat.substr(0, 3);
            label = cat + ": " + p.name;
        }
        if (label.size() > 23) label.resize(23);
        return label;
    }

    static std::string driveRootFromPluginFolder(const std::string& folder)
    {
        static const char* markers[] = { "/VST2 Plugins/", "/Plugins/", "/VST2 Plugins", "/Plugins" };
        for (const char* m : markers) {
            const size_t pos = folder.find(m);
            if (pos != std::string::npos && pos > 0)
                return folder.substr(0, pos);
        }
        return {};
    }

private:
    static bool isDirectory(const std::string& path)
    {
        struct stat st {};
        return ::stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }

    static bool isRegularFile(const std::string& path)
    {
        struct stat st {};
        return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    }

    static std::vector<std::string> listDirSorted(const std::string& path)
    {
        std::vector<std::string> out;
        DIR* d = ::opendir(path.c_str());
        if (!d) return out;
        while (struct dirent* de = ::readdir(d)) {
            if (de->d_name[0] == '.') continue;
            out.emplace_back(de->d_name);
        }
        ::closedir(d);
        std::sort(out.begin(), out.end());
        return out;
    }

    static bool hasJsonExt(const std::string& name)
    {
        if (name.size() < 6) return false;
        std::string ext = name.substr(name.size() - 5);
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        return ext == ".json";
    }

    static std::string stripExt(const std::string& name)
    {
        const size_t dot = name.rfind('.');
        return dot == std::string::npos ? name : name.substr(0, dot);
    }

    static std::string cleanBankName(const std::string& raw)
    {
        std::string s = raw;
        for (char& c : s) if (c == '_' || c == '-') c = ' ';
        return s;
    }

    void mergeOrAddBank(ExpansionBank&& bank)
    {
        for (auto& existing : banks_) {
            if (existing.name == bank.name) {
                existing.presets.insert(existing.presets.end(),
                                        std::make_move_iterator(bank.presets.begin()),
                                        std::make_move_iterator(bank.presets.end()));
                return;
            }
        }
        banks_.push_back(std::move(bank));
    }

    void loadBankFolder(const std::string& dir, const std::string& category, ExpansionBank& bank,
                        bool preserveFolderName = false)
    {
        for (const auto& entry : listDirSorted(dir)) {
            if (entry.empty() || entry[0] == '.') continue;
            const std::string full = dir + "/" + entry;
            if (isDirectory(full)) {
                const std::string subCat = category.empty() ? cleanBankName(entry) : category;
                loadBankFolder(full, subCat, bank, preserveFolderName);
            } else if (hasJsonExt(entry)) {
                loadJsonFile(full, bank.name, category, bank.presets, preserveFolderName);
            }
        }
    }

    void loadJsonFile(const std::string& path, const std::string& fallbackBankName,
                      const std::string& fallbackCat, std::vector<ExpansionPreset>& targetList,
                      bool preserveFolderName = false)
    {
        if (!isRegularFile(path)) return;
        std::ifstream f(path, std::ios::in | std::ios::binary);
        if (!f) return;
        std::ostringstream ss;
        ss << f.rdbuf();
        const std::string src = ss.str();
        if (src.empty() || src.size() > 2 * 1024 * 1024) return;

        mini_json::Value root;
        mini_json::Parser parser(src);
        if (!parser.parse(root) || root.type != mini_json::Value::Object) return;

        const mini_json::Value* arr = root.get("presets");
        bool isCandidates = false;
        if (!arr || arr->type != mini_json::Value::Array) {
            arr = root.get("candidates");
            isCandidates = true;
        }

        if (arr && arr->type == mini_json::Value::Array) {
            std::string packName = root.strOr("pack");
            if (packName.empty()) packName = root.strOr("title");
            if (packName.empty()) packName = root.strOr("name", fallbackBankName);

            const mini_json::Value* baseObj = root.get("base");

            bool anyPicked = false;
            if (isCandidates) {
                for (const auto& item : arr->arr) {
                    const auto* pk = item.get("pick");
                    if (pk && pk->type == mini_json::Value::Bool && pk->b) { anyPicked = true; break; }
                }
            }

            ExpansionBank packBank;
            packBank.name = packName.empty() ? fallbackBankName : packName;

            for (const auto& item : arr->arr) {
                if (item.type != mini_json::Value::Object) continue;
                const auto* pk = item.get("pick");
                if (isCandidates && anyPicked && (!pk || pk->type != mini_json::Value::Bool || !pk->b))
                    continue;
                if (!isCandidates && pk && pk->type == mini_json::Value::Bool && !pk->b)
                    continue;

                ExpansionPreset bp;
                if (parsePresetObject(item, baseObj, fallbackCat, "", bp))
                    packBank.presets.push_back(std::move(bp));
            }

            if (preserveFolderName) {
                targetList.insert(targetList.end(), std::make_move_iterator(packBank.presets.begin()),
                                  std::make_move_iterator(packBank.presets.end()));
            } else if (!packBank.presets.empty()) {
                mergeOrAddBank(std::move(packBank));
            }
            return;
        }

        // Single-preset JSON
        const size_t slash = path.rfind('/');
        const std::string baseName = stripExt(slash == std::string::npos ? path : path.substr(slash + 1));
        ExpansionPreset bp;
        if (parsePresetObject(root, nullptr, fallbackCat, cleanBankName(baseName), bp))
            targetList.push_back(std::move(bp));
    }

    void setParamClamped(std::vector<float>& vals, int idx, float v) const
    {
        if (idx < 0 || idx >= (int)specs_.size()) return;
        const auto& s = specs_[(size_t)idx];
        if (!s.automatable) return;
        if (!std::isfinite(v)) return;
        if (v < s.minVal) v = s.minVal;
        if (v > s.maxVal) v = s.maxVal;
        vals[(size_t)idx] = v;
    }

    void applyParamDict(std::vector<float>& vals, const mini_json::Value* dict) const
    {
        if (!dict || dict->type != mini_json::Value::Object) return;
        for (const auto& kv : dict->obj) {
            float v = 0.0f;
            if (kv.second.type == mini_json::Value::Number) v = (float)kv.second.num;
            else if (kv.second.type == mini_json::Value::Bool) v = kv.second.b ? 1.0f : 0.0f;
            else continue;

            auto it = idMap_.find(kv.first);
            if (it != idMap_.end())
                setParamClamped(vals, it->second, v);
        }
    }

    bool parsePresetObject(const mini_json::Value& obj, const mini_json::Value* baseObj,
                           const std::string& fallbackCat, const std::string& fallbackName,
                           ExpansionPreset& out) const
    {
        const mini_json::Value* params = obj.get("params");
        if (!params && !baseObj) return false;

        out.values.resize(specs_.size(), 0.0f);
        for (size_t i = 0; i < specs_.size(); ++i)
            out.values[i] = specs_[i].defVal;

        applyParamDict(out.values, baseObj);
        applyParamDict(out.values, params);

        out.name = obj.strOr("name", fallbackName);
        if (out.name.empty()) out.name = "Preset";
        out.category = normalizeCategory(obj.strOr("category", fallbackCat.empty() ? "User" : fallbackCat));
        return true;
    }

    std::vector<BankParamSpec> specs_;
    std::map<std::string, int> idMap_;
    std::set<std::string> visitedDirs_;
    std::vector<ExpansionBank> banks_;
};

} // namespace sidboy
