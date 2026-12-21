#include "ai/LocalTrainer.h"

#include <algorithm>
#include <cstdio>
#include <random>
#include <thread>

#ifdef PHOTOHELPER_HAS_LLAMA
#include "llama.h"

#include <cstring>
#endif

namespace ph {

#ifndef PHOTOHELPER_HAS_LLAMA

bool localTrainingAvailable() { return false; }

bool trainLocalModel(const std::string&, const std::vector<std::string>&, const std::string&, const TrainOptions&,
                     const std::function<bool(const TrainProgress&)>&, std::string& error) {
    error = "questa versione è stata compilata senza llama.cpp";
    return false;
}

#else

bool localTrainingAvailable() { return true; }

namespace {

void quietLog(ggml_log_level level, const char* text, void*) {
    if (level == GGML_LOG_LEVEL_ERROR) std::fputs(text, stderr);
}

struct LrState {
    float lr = 5e-5f;
    int epoch = 0, epochs = 1;
};

ggml_opt_optimizer_params lrParams(void* userdata) {
    const auto* s = static_cast<const LrState*>(userdata);
    ggml_opt_optimizer_params p = ggml_opt_get_default_optimizer_params(nullptr);
    // Discesa lineare fino a metà del valore iniziale nell'ultima epoca.
    const float t = s->epochs > 1 ? static_cast<float>(s->epoch) / static_cast<float>(s->epochs - 1) : 0.f;
    p.adamw.alpha = s->lr * (1.f - 0.5f * t);
    p.adamw.wd = 0.f;
    return p;
}

// ggml-opt non passa dati utente alle callback di avanzamento: si usa lo stato del thread.
struct EpochState {
    const std::function<bool(const TrainProgress&)>* cb = nullptr;
    TrainProgress progress;
    int64_t lastReport = -1;
};
thread_local EpochState* tEpoch = nullptr;

void onTrainBatch(bool train, ggml_opt_context_t, ggml_opt_dataset_t, ggml_opt_result_t result, int64_t ibatch,
                  int64_t ibatchMax, int64_t) {
    EpochState* s = tEpoch;
    if (!s || !train || !s->cb || ibatchMax <= 0) return;
    // Una notifica ogni 2% circa dell'epoca.
    const int64_t step = std::max<int64_t>(1, ibatchMax / 50);
    if (ibatch != ibatchMax && ibatch - s->lastReport < step) return;
    s->lastReport = ibatch;
    double loss = 0, unc = 0;
    ggml_opt_result_loss(result, &loss, &unc);
    s->progress.loss = loss;
    s->progress.fraction =
        (s->progress.epoch + static_cast<double>(ibatch) / static_cast<double>(ibatchMax)) / s->progress.epochs;
    (*s->cb)(s->progress);
}

bool quantizeTo(const std::string& in, const std::string& out, llama_ftype type, std::string& error) {
    llama_model_quantize_params qp = llama_model_quantize_default_params();
    qp.ftype = type;
    qp.allow_requantize = true;
    qp.nthread = static_cast<int32_t>(std::max(1u, std::thread::hardware_concurrency()));
    if (llama_model_quantize(in.c_str(), out.c_str(), &qp) != 0) {
        error = "conversione del modello non riuscita (" + in + ")";
        return false;
    }
    return true;
}

}  // namespace

bool trainLocalModel(const std::string& baseModel, const std::vector<std::string>& texts, const std::string& outModel,
                     const TrainOptions& options, const std::function<bool(const TrainProgress&)>& progress,
                     std::string& error) {
    if (texts.empty()) {
        error = "nessun esempio da addestrare";
        return false;
    }
    llama_log_set(quietLog, nullptr);
    llama_backend_init();

    // 1) Copia in F32: il calcolo dei gradienti non supporta i pesi quantizzati.
    const std::string f32Path = outModel + ".f32.tmp";
    const std::string trainedPath = outModel + ".addestrato.tmp";
    if (!quantizeTo(baseModel, f32Path, LLAMA_FTYPE_ALL_F32, error)) return false;

    llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    mp.load_mode = LLAMA_LOAD_MODE_NONE;  // pesi scrivibili in memoria
    llama_model* model = llama_model_load_from_file(f32Path.c_str(), mp);
    std::remove(f32Path.c_str());
    if (!model) {
        error = "impossibile caricare il modello da addestrare";
        return false;
    }

    int nCtx = std::max(32, options.context);
    llama_context_params cp = llama_context_default_params();
    cp.n_ctx = static_cast<uint32_t>(nCtx);
    cp.n_batch = static_cast<uint32_t>(nCtx);
    cp.n_ubatch = static_cast<uint32_t>(nCtx);
    cp.type_k = GGML_TYPE_F32;
    cp.type_v = GGML_TYPE_F32;
    cp.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_DISABLED;  // FLASH_ATTN_EXT non ha il passo all'indietro
    const int threads = options.threads > 0
                            ? options.threads
                            : static_cast<int>(std::max(1u, std::thread::hardware_concurrency() / 2));
    cp.n_threads = threads;
    cp.n_threads_batch = threads;
    llama_context* ctx = llama_init_from_model(model, cp);
    if (!ctx) {
        llama_model_free(model);
        error = "memoria insufficiente per l'addestramento";
        return false;
    }

    // llama.cpp può arrotondare il contesto: i blocchi del dataset devono avere la sua lunghezza esatta.
    nCtx = static_cast<int>(llama_n_ctx(ctx));

    // 2) Token: gli esempi in ordine casuale, uno dopo l'altro, ognuno preceduto da BOS.
    const llama_vocab* vocab = llama_model_get_vocab(model);
    std::vector<size_t> order(texts.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::mt19937 rng(1234);
    std::shuffle(order.begin(), order.end(), rng);
    std::vector<llama_token> stream;
    for (size_t i : order) {
        const std::string& t = texts[i];
        const int n = -llama_tokenize(vocab, t.c_str(), static_cast<int32_t>(t.size()), nullptr, 0, true, true);
        if (n <= 0) continue;
        std::vector<llama_token> tok(n);
        llama_tokenize(vocab, t.c_str(), static_cast<int32_t>(t.size()), tok.data(), n, true, true);
        stream.insert(stream.end(), tok.begin(), tok.end());
        const llama_token eos = llama_vocab_eos(vocab);
        if (eos != LLAMA_TOKEN_NULL) stream.push_back(eos);
    }
    while (!stream.empty() && static_cast<int>(stream.size()) < 2 * nCtx + 2) {
        const size_t n = stream.size();
        for (size_t i = 0; i < n; ++i) stream.push_back(stream[i]);
    }
    const int64_t stride = nCtx / 2;
    const int64_t ndata = (static_cast<int64_t>(stream.size()) - nCtx - 1) / stride;
    if (ndata <= 0) {
        llama_free(ctx);
        llama_model_free(model);
        error = "esempi troppo corti";
        return false;
    }
    ggml_opt_dataset_t dataset = ggml_opt_dataset_init(GGML_TYPE_I32, GGML_TYPE_I32, nCtx, nCtx, ndata, 1);
    auto* data = static_cast<llama_token*>(ggml_opt_dataset_data(dataset)->data);
    auto* labels = static_cast<llama_token*>(ggml_opt_dataset_labels(dataset)->data);
    for (int64_t i = 0; i < ndata; ++i) {
        std::memcpy(data + i * nCtx, stream.data() + i * stride, nCtx * sizeof(llama_token));
        std::memcpy(labels + i * nCtx, stream.data() + i * stride + 1, nCtx * sizeof(llama_token));
    }
    // 10% per la validazione quando gli esempi sono abbastanza.
    const int64_t split = ndata >= 20 ? ndata - std::max<int64_t>(1, ndata / 10) : ndata;

    // 3) Addestramento.
    LrState lr;
    lr.lr = options.learningRate;
    lr.epochs = std::max(1, options.epochs);
    llama_opt_params op{};
    op.n_ctx_train = 0;
    op.param_filter = llama_opt_param_filter_all;
    op.param_filter_ud = nullptr;
    op.get_opt_pars = lrParams;
    op.get_opt_pars_ud = &lr;
    op.optimizer_type = GGML_OPT_OPTIMIZER_TYPE_ADAMW;
    llama_opt_init(ctx, model, op);

    EpochState state;
    state.cb = progress ? &progress : nullptr;
    state.progress.epochs = lr.epochs;
    tEpoch = &state;
    ggml_opt_result_t resTrain = ggml_opt_result_init();
    ggml_opt_result_t resEval = ggml_opt_result_init();
    bool cancelled = false;
    for (int e = 0; e < lr.epochs && !cancelled; ++e) {
        lr.epoch = e;
        state.progress.epoch = e;
        state.lastReport = -1;
        llama_opt_epoch(ctx, dataset, resTrain, resEval, split, onTrainBatch, nullptr);
        if (split < ndata) {
            double loss = 0, unc = 0;
            ggml_opt_result_loss(resEval, &loss, &unc);
            state.progress.evalLoss = loss;
        }
        double loss = 0, unc = 0;
        ggml_opt_result_loss(resTrain, &loss, &unc);
        state.progress.loss = loss;
        state.progress.fraction = static_cast<double>(e + 1) / lr.epochs;
        if (state.cb && !(*state.cb)(state.progress)) cancelled = true;
        ggml_opt_result_reset(resTrain);
        ggml_opt_result_reset(resEval);
    }
    tEpoch = nullptr;
    ggml_opt_result_free(resTrain);
    ggml_opt_result_free(resEval);
    ggml_opt_dataset_free(dataset);

    if (cancelled) {
        llama_free(ctx);
        llama_model_free(model);
        error = "addestramento interrotto";
        return false;
    }

    // 4) Salvataggio (F32) e riconversione in Q8_0.
    const std::string savePath = options.quantize ? trainedPath : outModel;
    llama_model_save_to_file(model, savePath.c_str());
    llama_free(ctx);
    llama_model_free(model);
    if (options.quantize) {
        const bool ok = quantizeTo(trainedPath, outModel, LLAMA_FTYPE_MOSTLY_Q8_0, error);
        std::remove(trainedPath.c_str());
        if (!ok) return false;
    }
    return true;
}

#endif

}  // namespace ph
