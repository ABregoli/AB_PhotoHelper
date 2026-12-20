#include "Updater.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <urlmon.h>
#  include <wininet.h>
#else
#  include <sys/stat.h>
#  include <unistd.h>
#  include <climits>
#endif

#ifndef PHOTOHELPER_VERSION
#  define PHOTOHELPER_VERSION "0.0.0"
#endif

namespace ph {

// ---------------------------------------------------------------- Version

Version Version::parse(const std::string& text) {
    Version v;
    std::string s = text;
    size_t start = s.find_first_of("0123456789");
    if (start == std::string::npos) return v;
    s = s.substr(start);
    std::sscanf(s.c_str(), "%d.%d.%d", &v.major, &v.minor, &v.patch);
    return v;
}

std::string Version::str() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

bool Version::operator<(const Version& o) const {
    if (major != o.major) return major < o.major;
    if (minor != o.minor) return minor < o.minor;
    return patch < o.patch;
}

// ---------------------------------------------------------------- JSON minimale

namespace {

// Legge la stringa JSON che inizia in pos (sulle virgolette di apertura).
std::string readJsonString(const std::string& json, size_t pos) {
    std::string out;
    if (pos >= json.size() || json[pos] != '"') return out;
    for (size_t i = pos + 1; i < json.size(); ++i) {
        char c = json[i];
        if (c == '"') break;
        if (c == '\\' && i + 1 < json.size()) {
            char n = json[++i];
            switch (n) {
                case 'n': out += '\n'; break;
                case 'r': break;
                case 't': out += '\t'; break;
                case 'u': i += 4; out += '?'; break;
                default: out += n;
            }
        } else {
            out += c;
        }
    }
    return out;
}

// Restituisce il valore stringa della chiave a partire da from (o "" se assente).
std::string jsonValue(const std::string& json, const std::string& key, size_t from = 0, size_t* found = nullptr) {
    const std::string needle = "\"" + key + "\"";
    size_t p = json.find(needle, from);
    if (p == std::string::npos) return "";
    p = json.find(':', p + needle.size());
    if (p == std::string::npos) return "";
    p = json.find_first_not_of(" \t\r\n", p + 1);
    if (found) *found = p;
    return readJsonString(json, p);
}

std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string tempPath(const std::string& name) {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, buf);
    return std::string(buf, n) + name;
#else
    const char* t = std::getenv("TMPDIR");
    return std::string(t ? t : "/tmp") + "/" + name;
#endif
}

#ifdef _WIN32
std::wstring widen(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
std::string narrow(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}
#else
std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'')
            out += "'\\''";
        else
            out += c;
    }
    return out + "'";
}
#endif

}  // namespace

// ---------------------------------------------------------------- Updater

Updater::Updater(std::string repo) : repo_(std::move(repo)) {}

Version Updater::currentVersion() { return Version::parse(PHOTOHELPER_VERSION); }

const char* Updater::platformAssetName() {
#ifdef _WIN32
    return "photoHelper-windows-x64.exe";
#else
    return "photoHelper-linux-x64";
#endif
}

std::string Updater::executablePath() {
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    return narrow(std::wstring(buf, n));
#else
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n <= 0) return "";
    return std::string(buf, static_cast<size_t>(n));
#endif
}

void Updater::cleanupPreviousUpdate() {
    const std::string old = executablePath() + ".old";
#ifdef _WIN32
    DeleteFileW(widen(old).c_str());
#else
    std::remove(old.c_str());
#endif
}

ReleaseInfo Updater::parseRelease(const std::string& json) {
    ReleaseInfo info;
    info.tag = jsonValue(json, "tag_name");
    if (info.tag.empty()) {
        std::string msg = jsonValue(json, "message");
        info.error = msg.empty() ? "Risposta non valida dal server degli aggiornamenti." : "GitHub: " + msg;
        return info;
    }
    info.version = Version::parse(info.tag);
    info.notes = jsonValue(json, "body");
    info.pageUrl = jsonValue(json, "html_url");
    const std::string wanted = platformAssetName();
    size_t pos = 0, found = 0;
    while (true) {
        std::string url = jsonValue(json, "browser_download_url", pos, &found);
        if (url.empty()) break;
        const std::string file = url.substr(url.find_last_of('/') + 1);
        if (file == wanted) {
            info.assetUrl = url;
            break;
        }
        pos = found + 1;
    }
    info.ok = true;
    return info;
}

bool Updater::download(const std::string& url, const std::string& dest, std::string& error) {
#ifdef _WIN32
    const std::wstring wurl = widen(url);
    DeleteUrlCacheEntryW(wurl.c_str());
    HRESULT hr = URLDownloadToFileW(nullptr, wurl.c_str(), widen(dest).c_str(), 0, nullptr);
    if (FAILED(hr)) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "download fallito (0x%08lx)", static_cast<unsigned long>(hr));
        error = buf;
        return false;
    }
    return true;
#else
    std::string cmd = "curl -fsSL --max-time 120 -H 'Accept: application/vnd.github+json' -o " + shellQuote(dest) +
                      " " + shellQuote(url) + " 2>/dev/null";
    if (std::system(cmd.c_str()) != 0) {
        cmd = "wget -q -O " + shellQuote(dest) + " " + shellQuote(url) + " 2>/dev/null";
        if (std::system(cmd.c_str()) != 0) {
            error = "download fallito: serve curl o wget e una connessione a Internet";
            return false;
        }
    }
    return true;
#endif
}

ReleaseInfo Updater::checkLatest() const {
    const std::string dest = tempPath("photoHelper-release.json");
    std::string error;
    if (!download("https://api.github.com/repos/" + repo_ + "/releases/latest", dest, error)) {
        ReleaseInfo info;
        info.error = "Impossibile contattare GitHub (" + error + ").";
        return info;
    }
    ReleaseInfo info = parseRelease(readFile(dest));
    std::remove(dest.c_str());
    return info;
}

bool Updater::downloadAndInstall(const ReleaseInfo& info, std::string& error) const {
    if (info.assetUrl.empty()) {
        error = std::string("La release non contiene il pacchetto ") + platformAssetName() + ".";
        return false;
    }
    const std::string exe = executablePath();
    if (exe.empty()) {
        error = "Percorso dell'eseguibile non trovato.";
        return false;
    }
    const std::string fresh = exe + ".new";
    if (!download(info.assetUrl, fresh, error)) return false;
    std::ifstream check(fresh, std::ios::binary | std::ios::ate);
    if (!check || check.tellg() < 100 * 1024) {
        error = "Il file scaricato non è valido.";
        std::remove(fresh.c_str());
        return false;
    }
    check.close();
#ifdef _WIN32
    const std::wstring wexe = widen(exe), wold = widen(exe + ".old"), wnew = widen(fresh);
    DeleteFileW(wold.c_str());
    // Un eseguibile in uso non si può sovrascrivere ma si può rinominare.
    if (!MoveFileExW(wexe.c_str(), wold.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        error = "Impossibile sostituire l'eseguibile (permessi insufficienti?).";
        DeleteFileW(wnew.c_str());
        return false;
    }
    if (!MoveFileExW(wnew.c_str(), wexe.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(wold.c_str(), wexe.c_str(), MOVEFILE_REPLACE_EXISTING);
        error = "Impossibile installare la nuova versione.";
        return false;
    }
#else
    chmod(fresh.c_str(), 0755);
    if (std::rename(fresh.c_str(), exe.c_str()) != 0) {
        error = "Impossibile sostituire l'eseguibile (permessi insufficienti?).";
        std::remove(fresh.c_str());
        return false;
    }
#endif
    return true;
}

bool Updater::restart() {
    const std::string exe = executablePath();
#ifdef _WIN32
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + widen(exe) + L"\"";
    if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    std::exit(0);
#else
    execl(exe.c_str(), exe.c_str(), static_cast<char*>(nullptr));
    return false;
#endif
}

}  // namespace ph
