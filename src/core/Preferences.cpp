#include "Preferences.h"

#include "Equipment.h"

#include <filesystem>
#include <fstream>

namespace ph {

std::string Preferences::defaultPath() {
#ifdef _WIN32
    return EquipmentDatabase::libraryDir() + "\\preferenze.txt";
#else
    return EquipmentDatabase::libraryDir() + "/preferenze.txt";
#endif
}

bool Preferences::load(const std::string& path) {
    std::ifstream in(path);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        values_[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return true;
}

bool Preferences::save(const std::string& path) const {
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path(), ec);
    // Scrittura atomica: prima un file temporaneo, poi la sostituzione.
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp);
        if (!out) return false;
        out << "# Preferenze di photoHelper (create automaticamente alla chiusura)\n";
        for (const auto& [k, v] : values_) out << k << '=' << v << '\n';
        if (!out) return false;
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        std::filesystem::rename(tmp, path, ec);
    }
    return !ec;
}

std::string Preferences::getString(const std::string& key, const std::string& def) const {
    const auto it = values_.find(key);
    return it == values_.end() ? def : it->second;
}

int Preferences::getInt(const std::string& key, int def) const {
    const auto it = values_.find(key);
    if (it == values_.end()) return def;
    try {
        return std::stoi(it->second);
    } catch (...) {
        return def;
    }
}

void Preferences::set(const std::string& key, const std::string& value) {
    std::string v = value;
    for (auto& c : v)
        if (c == '\n' || c == '\r') c = ' ';
    values_[key] = v;
}

}  // namespace ph
