#pragma once
// Aggiornamento dell'applicazione da GitHub Releases.
//
// 1. checkLatest() legge https://api.github.com/repos/<repo>/releases/latest
// 2. confronta il tag (es. v1.2.0) con la versione in esecuzione
// 3. downloadAndInstall() scarica l'asset per la piattaforma corrente
//    (photoHelper-windows-x64.exe oppure photoHelper-linux-x64) e sostituisce l'eseguibile.
//    Su Windows l'eseguibile in uso viene rinominato in .old e rimosso al successivo avvio.
// 4. restart() avvia la nuova versione.

#include <string>

namespace ph {

struct Version {
    int major = 0, minor = 0, patch = 0;
    static Version parse(const std::string& text);  // accetta "v1.2.3" o "1.2"
    std::string str() const;
    bool operator<(const Version& o) const;
};

struct ReleaseInfo {
    bool ok = false;
    std::string error;
    Version version;
    std::string tag;
    std::string notes;
    std::string assetUrl;   // vuoto se non c'è un pacchetto per questa piattaforma
    std::string pageUrl;
};

class Updater {
public:
    explicit Updater(std::string repo);

    static Version currentVersion();
    static const char* platformAssetName();
    static std::string executablePath();
    // Rimuove l'eventuale eseguibile .old lasciato da un aggiornamento precedente.
    static void cleanupPreviousUpdate();

    ReleaseInfo checkLatest() const;                       // bloccante: usare da un thread
    bool downloadAndInstall(const ReleaseInfo& info, std::string& error) const;  // bloccante
    static bool restart();

    // Funzioni pure, testabili.
    static ReleaseInfo parseRelease(const std::string& json);

    // Scarica un file (segue i reindirizzamenti di GitHub). Bloccante.
    static bool download(const std::string& url, const std::string& dest, std::string& error);

private:
    std::string repo_;
};

}  // namespace ph
