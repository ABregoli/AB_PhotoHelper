#pragma once
// Esecuzione dei calcoli del motore su CPU o su GPU.
//
// La GPU è usata tramite OpenCL, caricato a runtime (OpenCL.dll su Windows, libOpenCL.so.1 su Linux):
// l'eseguibile non dipende da OpenCL e, se il driver non c'è o fallisce, si torna alla CPU.
// Le funzioni di calcolo sono le stesse per CPU e GPU (ComputeKernels.cl.h).

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace ph {

class ComputeBackend {
public:
    enum class Mode { Auto, Cpu, Gpu };

    static ComputeBackend& instance();

    void setMode(Mode m) { mode_ = m; }
    Mode mode() const { return mode_; }

    // Inizializza OpenCL (una volta sola). Restituisce true se è disponibile un dispositivo.
    bool gpuAvailable();
    std::string gpuDeviceName();  // vuoto se non disponibile
    bool gpuIsRealGpu();          // false se il dispositivo OpenCL è una CPU
    std::string lastBackendUsed() const { return lastUsed_; }
    std::string gpuError() const { return error_; }

    // Valuta i candidati: cand = [n, t, iso, dofTotal, farInfinite] * count; out = [cost, err] * count.
    void evaluateCandidates(const std::vector<double>& params, const std::vector<double>& cand,
                            std::vector<double>& out);

    // Mappa EV100 del piano: lights = [x, y, angolo(rad), lux1m, 0] * n; out width*height valori.
    void lightMap(const std::vector<double>& lights, double ambientLux, double originX, double originY,
                  double metersPerPixel, int width, int height, std::vector<float>& out);

    // Anteprima dello scatto (kernel render_shot di ShotKernel.cl). I dati sono già impacchettati da
    // ShotRender; restituisce false se la GPU non è usabile o il calcolo fallisce (si torna alla CPU).
    struct ShotJob {
        std::vector<float> params, geo, figurePrims, figures, lights;
        int geoCount = 0, figureCount = 0, lightCount = 0;
        int width = 0, height = 0, supersample = 1;
    };
    bool wantsGpuForShot();  // modalità GPU, oppure automatica con una GPU vera
    bool renderShot(const ShotJob& job, std::vector<float>& lin, std::vector<float>& depth, std::vector<uint8_t>& mask);

    ~ComputeBackend();

private:
    ComputeBackend() = default;
    bool useGpu(size_t workItems);
    bool initOpenCl();
    bool gpuEvaluate(const std::vector<double>& params, const std::vector<double>& cand, std::vector<double>& out);
    bool gpuLightMap(const std::vector<double>& lights, double ambientLux, double originX, double originY,
                     double metersPerPixel, int width, int height, std::vector<float>& out);

    bool initShotKernel();

    std::mutex mutex_;  // le code e i kernel OpenCL non vanno usati da due thread insieme
    bool shotTried_ = false;
    bool shotReady_ = false;
    Mode mode_ = Mode::Auto;
    bool initTried_ = false;
    bool ready_ = false;
    bool realGpu_ = false;
    std::string deviceName_;
    std::string error_;
    std::string lastUsed_ = "CPU";
    struct Impl;
    Impl* impl_ = nullptr;
};

const char* computeModeLabel(ComputeBackend::Mode m);

}  // namespace ph
