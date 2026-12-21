#include "ai/PersonalDataset.h"

#include "ai/AiDataset.h"
#include "core/Equipment.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

namespace ph {

namespace {

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        switch (c) {
            case '"': o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\n': o += "\\n"; break;
            case '\t': o += "\\t"; break;
            case '\r': break;
            default: o += c;
        }
    }
    return o;
}

// Oggetto JSON piatto (valori stringa o numero): quanto basta per il file del dataset.
bool parseFlatJson(const std::string& line, std::map<std::string, std::string>& out) {
    size_t i = line.find('{');
    if (i == std::string::npos) return false;
    ++i;
    auto skipWs = [&] {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == ',' || line[i] == '\r')) ++i;
    };
    auto readString = [&](std::string& s) {
        if (i >= line.size() || line[i] != '"') return false;
        ++i;
        while (i < line.size() && line[i] != '"') {
            char c = line[i++];
            if (c == '\\' && i < line.size()) {
                const char n = line[i++];
                c = n == 'n' ? '\n' : n == 't' ? '\t' : n;
            }
            s += c;
        }
        if (i >= line.size()) return false;
        ++i;
        return true;
    };
    while (true) {
        skipWs();
        if (i >= line.size()) return false;
        if (line[i] == '}') return true;
        std::string key, value;
        if (!readString(key)) return false;
        skipWs();
        if (i >= line.size() || line[i] != ':') return false;
        ++i;
        skipWs();
        if (i < line.size() && line[i] == '"') {
            if (!readString(value)) return false;
        } else {
            while (i < line.size() && line[i] != ',' && line[i] != '}') value += line[i++];
        }
        out[key] = value;
    }
}

double num(const std::map<std::string, std::string>& m, const char* k) {
    auto it = m.find(k);
    return it == m.end() ? 0.0 : std::atof(it->second.c_str());
}
std::string str(const std::map<std::string, std::string>& m, const char* k) {
    auto it = m.find(k);
    return it == m.end() ? std::string() : it->second;
}

std::string settingsLine(const AiSettings& s) {
    return "Diaframma " + SettingsEngine::formatAperture(s.aperture) + " | Tempo " +
           SettingsEngine::formatShutter(s.shutterS) + " | ISO " + std::to_string(s.iso) + " | Bianco " +
           std::to_string(s.whiteBalanceK) + " K\n";
}

bool sameSettings(const AiSettings& a, const AiSettings& b) {
    auto close = [](double x, double y) { return x > 0 && y > 0 && std::fabs(std::log2(x / y)) < 0.17; };
    return close(a.aperture, b.aperture) && close(a.shutterS, b.shutterS) && close(a.iso, b.iso) &&
           std::abs(a.whiteBalanceK - b.whiteBalanceK) < 150;
}

std::string nowText() {
    const std::time_t t = std::time(nullptr);
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", std::localtime(&t));
    return buf;
}

}  // namespace

std::string PersonalDataset::defaultPath() {
    return EquipmentDatabase::libraryDir() + "/dataset_personale.jsonl";
}

PersonalExample PersonalDataset::fromAnalysis(const std::string& photoPath, const PhotoAnalysis& a, const Scene& scene,
                                              const Recommendation& rec, bool& ok, std::string& why) {
    PersonalExample e;
    ok = false;
    const ExifInfo& ex = a.exif;
    if (!(ex.aperture > 0 && ex.shutterS > 0 && ex.iso > 0)) {
        why = "la foto non ha gli EXIF di diaframma, tempo e ISO";
        return e;
    }
    if (!rec.valid || !scene.shootPoint()) {
        why = "la scena sul piano non è valutabile (serve un punto di scatto e un soggetto)";
        return e;
    }
    const auto slash = photoPath.find_last_of("/\\");
    e.photo = slash == std::string::npos ? photoPath : photoPath.substr(slash + 1);
    char key[160];
    std::snprintf(key, sizeof key, "|%s %s|%.1f|%.6f|%d", ex.make.c_str(), ex.model.c_str(), ex.aperture, ex.shutterS,
                  ex.iso);
    e.id = e.photo + key;
    e.date = nowText();
    e.scenePrompt = aiScenePrompt(scene, rec);
    const std::string full = aiAnswer(rec);
    const auto nl = full.find('\n');
    e.answerRest = nl == std::string::npos ? std::string() : full.substr(nl + 1);
    const int wb = a.suggestedWhiteBalanceK > 0 ? a.suggestedWhiteBalanceK : rec.whiteBalanceK;
    e.shot = {ex.aperture, ex.shutterS, ex.iso, wb};
    e.corrected = e.shot;
    if (a.hasNewSettings) {
        if (a.newAperture > 0) e.corrected.aperture = a.newAperture;
        if (a.newShutterS > 0) e.corrected.shutterS = a.newShutterS;
        if (a.newIso > 0) e.corrected.iso = a.newIso;
    }
    ok = true;
    return e;
}

bool PersonalDataset::load(const std::string& path) {
    path_ = path;
    examples_.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::map<std::string, std::string> m;
        if (!parseFlatJson(line, m)) continue;
        PersonalExample e;
        e.id = str(m, "id");
        if (e.id.empty()) continue;
        e.photo = str(m, "foto");
        e.date = str(m, "data");
        e.scenePrompt = str(m, "scena");
        e.answerRest = str(m, "resto");
        e.shot = {num(m, "f"), num(m, "t"), static_cast<int>(num(m, "iso")), static_cast<int>(num(m, "bianco"))};
        e.corrected = {num(m, "f_corr"), num(m, "t_corr"), static_cast<int>(num(m, "iso_corr")),
                       static_cast<int>(num(m, "bianco_corr"))};
        e.rating = std::clamp(static_cast<int>(num(m, "voto")), 0, 5);
        e.trained = num(m, "addestrata") != 0;
        examples_.push_back(std::move(e));
    }
    return true;
}

bool PersonalDataset::save() const {
    if (path_.empty()) return false;
    std::ofstream out(path_, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (const auto& e : examples_) {
        char nums[300];
        std::snprintf(nums, sizeof nums,
                      "\"f\": %.2f, \"t\": %.8f, \"iso\": %d, \"bianco\": %d, \"f_corr\": %.2f, \"t_corr\": %.8f, "
                      "\"iso_corr\": %d, \"bianco_corr\": %d, \"voto\": %d, \"addestrata\": %d",
                      e.shot.aperture, e.shot.shutterS, e.shot.iso, e.shot.whiteBalanceK, e.corrected.aperture,
                      e.corrected.shutterS, e.corrected.iso, e.corrected.whiteBalanceK, e.rating, e.trained ? 1 : 0);
        out << "{\"id\": \"" << esc(e.id) << "\", \"foto\": \"" << esc(e.photo) << "\", \"data\": \"" << esc(e.date)
            << "\", " << nums << ", \"scena\": \"" << esc(e.scenePrompt) << "\", \"resto\": \"" << esc(e.answerRest)
            << "\"}\n";
    }
    return static_cast<bool>(out);
}

int PersonalDataset::upsert(PersonalExample e) {
    for (size_t i = 0; i < examples_.size(); ++i)
        if (examples_[i].id == e.id) {
            if (e.rating == 0) e.rating = examples_[i].rating;
            e.date = examples_[i].date;
            e.trained = false;
            examples_[i] = std::move(e);
            return static_cast<int>(i);
        }
    e.trained = false;
    examples_.push_back(std::move(e));
    return static_cast<int>(examples_.size()) - 1;
}

bool PersonalDataset::setRating(const std::string& id, int rating) {
    for (auto& e : examples_)
        if (e.id == id) {
            rating = std::clamp(rating, 0, 5);
            if (e.rating != rating) {
                e.rating = rating;
                e.trained = false;
            }
            return true;
        }
    return false;
}

bool PersonalDataset::remove(const std::string& id) {
    const auto it = std::find_if(examples_.begin(), examples_.end(), [&](const PersonalExample& e) { return e.id == id; });
    if (it == examples_.end()) return false;
    examples_.erase(it);
    return true;
}

const PersonalExample* PersonalDataset::find(const std::string& id) const {
    for (const auto& e : examples_)
        if (e.id == id) return &e;
    return nullptr;
}

int PersonalDataset::untrainedCount() const {
    return static_cast<int>(std::count_if(examples_.begin(), examples_.end(),
                                          [](const PersonalExample& e) { return !e.trained && usable(e); }));
}

int PersonalDataset::usableCount() const {
    return static_cast<int>(std::count_if(examples_.begin(), examples_.end(), usable));
}

void PersonalDataset::markAllTrained() {
    for (auto& e : examples_) e.trained = true;
}

void PersonalDataset::markTrained(const std::vector<std::pair<std::string, int>>& snapshot) {
    for (const auto& [id, rating] : snapshot)
        for (auto& e : examples_)
            if (e.id == id && e.rating == rating) e.trained = true;
}

bool PersonalDataset::usable(const PersonalExample& e) {
    if (e.scenePrompt.empty() || e.shot.aperture <= 0) return false;
    if (e.rating == 1 || e.rating == 2) return !sameSettings(e.shot, e.corrected);
    return true;
}

int PersonalDataset::copies(const PersonalExample& e) {
    if (!usable(e)) return 0;
    return e.rating == 5 ? 3 : e.rating == 4 ? 2 : 1;
}

AiSettings PersonalDataset::target(const PersonalExample& e) {
    return e.rating >= 4 ? e.shot : e.corrected;
}

std::string PersonalDataset::targetAnswer(const PersonalExample& e) {
    return settingsLine(target(e)) + e.answerRest + kAiAnswerEnd;
}

std::vector<std::string> PersonalDataset::trainingTexts(int replay, unsigned seed) const {
    std::vector<std::string> texts;
    for (const auto& e : examples_) {
        const int n = copies(e);
        for (int i = 0; i < n; ++i) texts.push_back(aiChatPrompt(e.scenePrompt) + targetAnswer(e));
    }
    if (replay > 0)
        for (const auto& r : aiDatasetExamples(replay, seed)) texts.push_back(r.first + r.second);
    return texts;
}

int PersonalDataset::exportJsonl(std::ostream& out, int replay, unsigned seed) const {
    int n = 0;
    for (const auto& e : examples_)
        for (int i = 0; i < copies(e); ++i, ++n) writeAiExample(out, aiChatPrompt(e.scenePrompt), targetAnswer(e));
    if (replay > 0)
        for (const auto& r : aiDatasetExamples(replay, seed)) writeAiExample(out, r.first, r.second), ++n;
    return n;
}

}  // namespace ph
