// Prima di qualsiasi include: windows.h non deve definire le macro min e max.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "LocalLlm.h"

#include "core/Equipment.h"
#include "core/Updater.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <thread>
#include <vector>

#ifdef PHOTOHELPER_HAS_LLAMA
#include "llama.h"
#endif

namespace ph {

std::string LocalLlm::defaultModelPath() {
    namespace fs = std::filesystem;
    std::vector<fs::path> candidates;
    std::error_code ec;
    const fs::path exeDir = fs::path(Updater::executablePath()).parent_path();
    candidates.push_back(exeDir / miniModelFileName());
    candidates.push_back(exeDir / "models" / miniModelFileName());
    candidates.push_back(fs::path(EquipmentDatabase::libraryDir()) / "modelli" / miniModelFileName());
    for (const auto& c : candidates)
        if (fs::is_regular_file(c, ec)) return c.string();
    return {};
}

#ifdef PHOTOHELPER_HAS_LLAMA

namespace {
// llama.cpp scrive molto sul terminale: teniamo solo gli errori.
void quietLog(ggml_log_level level, const char* text, void*) {
    if (level == GGML_LOG_LEVEL_ERROR) std::fputs(text, stderr);
}

void initBackend() {
    static bool done = false;
    if (done) return;
    done = true;
    llama_log_set(quietLog, nullptr);
    llama_backend_init();
}

std::string metaString(const llama_model* m, const char* key) {
    char buf[512] = {0};
    return llama_model_meta_val_str(m, key, buf, sizeof buf) >= 0 ? std::string(buf) : std::string();
}
}  // namespace

struct LocalLlm::Impl {
    llama_model* model = nullptr;
};

LocalLlm::LocalLlm() : impl_(new Impl) {}
LocalLlm::~LocalLlm() { unload(); }

bool LocalLlm::available() { return true; }

bool LocalLlm::load(const std::string& path, std::string& error) {
    unload();
    initBackend();
    llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 0;  // backend CPU: funziona ovunque, il modello mini risponde in un attimo
    impl_->model = llama_model_load_from_file(path.c_str(), mp);
    if (!impl_->model) {
        error = "impossibile caricare il modello (file GGUF non valido o architettura non supportata)";
        return false;
    }
    path_ = path;
    return true;
}

void LocalLlm::unload() {
    if (impl_ && impl_->model) {
        llama_model_free(impl_->model);
        impl_->model = nullptr;
    }
    path_.clear();
}

bool LocalLlm::loaded() const { return impl_->model != nullptr; }

std::string LocalLlm::description() const {
    if (!loaded()) return {};
    char desc[256] = {0};
    llama_model_desc(impl_->model, desc, sizeof desc);
    std::string name = metaString(impl_->model, "general.name");
    char buf[128];
    std::snprintf(buf, sizeof buf, "%.1f M parametri, %.1f MB", llama_model_n_params(impl_->model) / 1e6,
                  llama_model_size(impl_->model) / 1048576.0);
    return (name.empty() ? std::string() : name + " - ") + desc + " (" + buf + ")";
}

bool LocalLlm::isPhotoHelperModel() const {
    if (!loaded()) return false;
    std::string name = metaString(impl_->model, "general.name");
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return name.find("photohelper") != std::string::npos;
}

bool LocalLlm::hasChatTemplate() const {
    return loaded() && llama_model_chat_template(impl_->model, nullptr) != nullptr;
}

std::string LocalLlm::chatPrompt(const std::string& system, const std::string& user) const {
    const char* tmpl = loaded() ? llama_model_chat_template(impl_->model, nullptr) : nullptr;
    if (tmpl) {
        const llama_chat_message msgs[2] = {{"system", system.c_str()}, {"user", user.c_str()}};
        std::vector<char> buf(2 * (system.size() + user.size()) + 1024);
        int n = llama_chat_apply_template(tmpl, msgs, 2, true, buf.data(), static_cast<int32_t>(buf.size()));
        if (n > static_cast<int>(buf.size())) {
            buf.resize(n + 1);
            n = llama_chat_apply_template(tmpl, msgs, 2, true, buf.data(), static_cast<int32_t>(buf.size()));
        }
        if (n > 0) return std::string(buf.data(), n);
    }
    // Template non riconosciuto: formato semplice.
    return system + "\n\n### Domanda\n" + user + "\n\n### Risposta\n";
}

bool LocalLlm::generate(const std::string& prompt, int maxTokens, const std::string& stopText, std::string& out,
                        std::string& error, const std::function<bool(const std::string&)>& onPiece) {
    out.clear();
    if (!loaded()) {
        error = "nessun modello caricato";
        return false;
    }
    const llama_vocab* vocab = llama_model_get_vocab(impl_->model);
    const int nPrompt = -llama_tokenize(vocab, prompt.c_str(), static_cast<int32_t>(prompt.size()), nullptr, 0, true, true);
    if (nPrompt <= 0) {
        error = "testo non convertibile in token";
        return false;
    }
    std::vector<llama_token> tokens(nPrompt);
    llama_tokenize(vocab, prompt.c_str(), static_cast<int32_t>(prompt.size()), tokens.data(), nPrompt, true, true);

    llama_context_params cp = llama_context_default_params();
    cp.n_ctx = static_cast<uint32_t>(nPrompt + maxTokens + 8);
    cp.n_batch = static_cast<uint32_t>(std::max(nPrompt, 32));
    const int threads = static_cast<int>(std::max(1u, std::min(8u, std::thread::hardware_concurrency())));
    cp.n_threads = threads;
    cp.n_threads_batch = threads;
    llama_context* ctx = llama_init_from_model(impl_->model, cp);
    if (!ctx) {
        error = "memoria insufficiente per il contesto del modello";
        return false;
    }
    llama_sampler* smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(smpl, llama_sampler_init_greedy());
    llama_batch_ext* batch = llama_batch_ext_init(ctx);

    auto setTokens = [&](const llama_token* t, int n, llama_pos pos0) {
        llama_batch_ext_clear(batch);
        for (int i = 0; i < n; ++i) {
            const int32_t idx = llama_batch_ext_add_token(batch, 0, t[i]);
            const llama_pos pos = pos0 + i;
            llama_batch_ext_set_pos(batch, idx, &pos);
        }
        llama_batch_ext_set_output_logits(batch, n - 1, true);
    };

    bool ok = true;
    setTokens(tokens.data(), nPrompt, 0);
    int pos = 0, n = nPrompt;
    for (int produced = 0; produced < maxTokens; ++produced) {
        if (llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
            error = "errore durante il calcolo del modello";
            ok = false;
            break;
        }
        pos += n;
        llama_token tok = llama_sampler_sample(smpl, ctx, -1);
        if (llama_vocab_is_eog(vocab, tok)) break;
        char buf[256];
        const int len = llama_token_to_piece(vocab, tok, buf, sizeof buf, 0, false);
        if (len > 0) {
            const std::string piece(buf, len);
            out += piece;
            if (onPiece && !onPiece(piece)) break;
        }
        if (!stopText.empty() && out.find(stopText) != std::string::npos) {
            out.erase(out.find(stopText));
            break;
        }
        setTokens(&tok, 1, pos);
        n = 1;
    }
    llama_batch_ext_free(batch);
    llama_sampler_free(smpl);
    llama_free(ctx);
    // SentencePiece mette uno spazio davanti alla prima parola.
    const size_t first = out.find_first_not_of(" \n");
    out = first == std::string::npos ? std::string() : out.substr(first);
    return ok;
}

#else  // senza llama.cpp

struct LocalLlm::Impl {};
LocalLlm::LocalLlm() : impl_(new Impl) {}
LocalLlm::~LocalLlm() = default;
bool LocalLlm::available() { return false; }
bool LocalLlm::load(const std::string&, std::string& error) {
    error = "photoHelper è stato compilato senza llama.cpp";
    return false;
}
void LocalLlm::unload() {}
bool LocalLlm::loaded() const { return false; }
std::string LocalLlm::description() const { return {}; }
bool LocalLlm::isPhotoHelperModel() const { return false; }
bool LocalLlm::hasChatTemplate() const { return false; }
std::string LocalLlm::chatPrompt(const std::string& system, const std::string& user) const { return system + "\n" + user; }
bool LocalLlm::generate(const std::string&, int, const std::string&, std::string& out, std::string& error,
                        const std::function<bool(const std::string&)>&) {
    out.clear();
    error = "photoHelper è stato compilato senza llama.cpp";
    return false;
}

#endif

}  // namespace ph
