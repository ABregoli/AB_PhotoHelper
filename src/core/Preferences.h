#pragma once
// Preferenze dell'applicazione ricordate tra un avvio e l'altro (finestra, pannelli, elaborazione,
// vista del piano, anteprima). File di testo "chiave=valore" nella cartella utente di photoHelper,
// accanto alla libreria: %APPDATA%\photoHelper\preferenze.txt o ~/.config/photoHelper/preferenze.txt.

#include <map>
#include <string>

namespace ph {

class Preferences {
public:
    // Percorso predefinito del file.
    static std::string defaultPath();

    bool load(const std::string& path);
    bool save(const std::string& path) const;

    bool has(const std::string& key) const { return values_.count(key) != 0; }
    std::string getString(const std::string& key, const std::string& def = "") const;
    int getInt(const std::string& key, int def) const;
    bool getBool(const std::string& key, bool def) const { return getInt(key, def ? 1 : 0) != 0; }

    void set(const std::string& key, const std::string& value);
    void set(const std::string& key, int value) { set(key, std::to_string(value)); }
    void set(const std::string& key, bool value) { set(key, value ? 1 : 0); }

private:
    std::map<std::string, std::string> values_;
};

}  // namespace ph
