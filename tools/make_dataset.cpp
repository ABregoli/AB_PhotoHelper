// Generatore del dataset per il modello locale (llama.cpp): vedi src/ai/AiDataset.h.
//
// Uso: photohelper_dataset [numero di scene] [seme] > dataset.jsonl
// (lo stesso si ottiene con: photoHelper --genera-dataset dataset.jsonl [numero] [seme])

#include "ai/AiDataset.h"

#include <cstdio>
#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
    const int count = argc > 1 ? std::atoi(argv[1]) : 1000;
    const unsigned seed = argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 1u;
    const int written = ph::writeAiDataset(count, seed, std::cout);
    std::fprintf(stderr, "%d scene scritte\n", written);
    return written > 0 ? 0 : 1;
}
