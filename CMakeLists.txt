cmake_minimum_required(VERSION 3.16)

project(photoHelper VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Versione mostrata nell'app e usata dall'aggiornamento automatico.
# In CI viene impostata dal tag della release (es. -DPHOTOHELPER_VERSION=1.2.0).
set(PHOTOHELPER_VERSION "${PROJECT_VERSION}" CACHE STRING "Versione dell'applicazione")
# Repository GitHub da cui scaricare gli aggiornamenti (owner/nome).
set(PHOTOHELPER_UPDATE_REPO "ABregoli/AB_PhotoHelper" CACHE STRING "Repository GitHub per gli aggiornamenti")
option(PHOTOHELPER_STATIC_FLTK "Collega FLTK staticamente (eseguibile portabile)" OFF)
option(PHOTOHELPER_BUILD_TESTS "Compila i test del motore" ON)

find_package(Threads REQUIRED)

# --------------------------------------------------------------------- libreria core (senza GUI)
# Sorgente OpenCL incorporato nell'eseguibile (stesso file usato dal C++).
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/src/ai/ComputeKernels.cl.h PH_KERNEL_SOURCE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/KernelSource.h.tmp
  "// Generato da CMake a partire da src/ai/ComputeKernels.cl.h: non modificare.\n#pragma once\nstatic const char* kKernelSource = R\"PHKERNEL(${PH_KERNEL_SOURCE})PHKERNEL\";\n")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/generated/KernelSource.h.tmp
               ${CMAKE_CURRENT_BINARY_DIR}/generated/KernelSource.h COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/ai/ComputeKernels.cl.h)
# Kernel dell'anteprima dello scatto: incorporato come array di byte (MSVC limita la lunghezza
# delle stringhe letterali, non quella degli array).
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/src/ai/ShotKernel.cl PH_SHOT_KERNEL_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," PH_SHOT_KERNEL_BYTES "${PH_SHOT_KERNEL_HEX}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/ShotKernelSource.h.tmp
  "// Generato da CMake a partire da src/ai/ShotKernel.cl: non modificare.\n#pragma once\nstatic const unsigned char kShotKernelSource[] = {${PH_SHOT_KERNEL_BYTES} 0};\n")
configure_file(${CMAKE_CURRENT_BINARY_DIR}/generated/ShotKernelSource.h.tmp
               ${CMAKE_CURRENT_BINARY_DIR}/generated/ShotKernelSource.h COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS src/ai/ShotKernel.cl)

# --------------------------------------------------------------------- llama.cpp (modello AI locale)
# Scaricato alla configurazione e collegato staticamente, solo il backend CPU: l'eseguibile resta
# unico e portabile. Versione fissata per non dipendere dai cambi di API.
option(PHOTOHELPER_LLAMA "Includi llama.cpp per l'assistente AI locale" ON)
set(PHOTOHELPER_LLAMA_TAG "b13581" CACHE STRING "Versione (tag) di llama.cpp")
if(PHOTOHELPER_LLAMA)
  include(FetchContent)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_COMMON OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
  set(LLAMA_BUILD_APP OFF CACHE BOOL "" FORCE)
  set(LLAMA_OPENSSL OFF CACHE BOOL "" FORCE)
  set(LLAMA_CURL OFF CACHE BOOL "" FORCE)
  set(LLAMA_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
  set(GGML_NATIVE OFF CACHE BOOL "" FORCE)   # eseguibile per qualunque PC x86-64, non solo per chi compila
  set(GGML_OPENMP OFF CACHE BOOL "" FORCE)   # thread di ggml: niente dipendenza da libgomp
  set(GGML_CCACHE OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(llama_cpp
    GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
    GIT_TAG ${PHOTOHELPER_LLAMA_TAG}
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(llama_cpp)
  if(MINGW)
    # Gli header MinGW di Ubuntu non hanno le API di Windows 8+ usate da ggml (power throttling):
    # con Windows 7 come base ggml salta quelle ottimizzazioni facoltative.
    foreach(t ggml-base ggml-cpu ggml llama)
      if(TARGET ${t})
        target_compile_definitions(${t} PRIVATE _WIN32_WINNT=0x0601)
      endif()
    endforeach()
  endif()
endif()

add_library(photohelper_core STATIC
  src/core/Equipment.cpp
  src/core/Locations.cpp
  src/core/PhotoAnalysis.cpp
  src/core/Preferences.cpp
  src/core/Scene.cpp
  src/core/ShotRender.cpp
  src/core/Updater.cpp
  src/ai/AiDataset.cpp
  src/ai/AiPrompt.cpp
  src/ai/ComputeBackend.cpp
  src/ai/LocalLlm.cpp
  src/ai/LocalTrainer.cpp
  src/ai/PersonalDataset.cpp
  src/ai/SettingsEngine.cpp
)
target_include_directories(photohelper_core PUBLIC src PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
if(PHOTOHELPER_LLAMA)
  target_link_libraries(photohelper_core PUBLIC llama)
  target_compile_definitions(photohelper_core PUBLIC PHOTOHELPER_HAS_LLAMA)
endif()
target_link_libraries(photohelper_core PUBLIC ${CMAKE_DL_LIBS} Threads::Threads)
target_compile_definitions(photohelper_core PUBLIC
  PHOTOHELPER_VERSION="${PHOTOHELPER_VERSION}"
  PHOTOHELPER_UPDATE_REPO="${PHOTOHELPER_UPDATE_REPO}")
if(WIN32)
  target_link_libraries(photohelper_core PUBLIC urlmon wininet)
  # windows.h (incluso anche da FLTK) definisce le macro min/max che rompono std::min/std::max.
  target_compile_definitions(photohelper_core PUBLIC NOMINMAX)
endif()
if(MSVC)
  target_compile_definitions(photohelper_core PUBLIC _CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
endif()
if(MSVC)
  target_compile_options(photohelper_core PRIVATE /W4 /utf-8)
else()
  target_compile_options(photohelper_core PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

# --------------------------------------------------------------------- FLTK
# Prima il pacchetto CMake di FLTK (1.3.x installato da sorgenti, 1.4.x, vcpkg, MSYS2),
# poi il modulo FindFLTK di CMake (pacchetti di sistema Linux).
find_program(PH_FLTK_CONFIG fltk-config)
if(PHOTOHELPER_STATIC_FLTK AND PH_FLTK_CONFIG AND NOT WIN32)
  # Eseguibile Linux portabile: libfltk.a + librerie X11 di sistema.
  execute_process(COMMAND ${PH_FLTK_CONFIG} --cxxflags OUTPUT_VARIABLE PH_FLTK_CXX OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${PH_FLTK_CONFIG} --use-images --ldstaticflags OUTPUT_VARIABLE PH_FLTK_STATIC OUTPUT_STRIP_TRAILING_WHITESPACE)
  separate_arguments(PH_FLTK_LIBS UNIX_COMMAND "${PH_FLTK_STATIC}")
  # Anche JPEG, PNG e zlib statici, se disponibili: i nomi delle librerie cambiano tra le distribuzioni.
  foreach(lib jpeg png z)
    find_library(PH_STATIC_${lib} NAMES lib${lib}.a lib${lib}16.a)
    if(PH_STATIC_${lib})
      list(TRANSFORM PH_FLTK_LIBS REPLACE "^-l${lib}$" "${PH_STATIC_${lib}}")
    endif()
  endforeach()
  string(REGEX MATCHALL "-I[^ ]+" PH_FLTK_INC_FLAGS "${PH_FLTK_CXX}")
  string(REPLACE "-I" "" PH_FLTK_INCLUDES "${PH_FLTK_INC_FLAGS}")
else()
  find_package(FLTK CONFIG QUIET)
  if(TARGET fltk::fltk)
    set(PH_FLTK_LIBS fltk::images fltk::fltk)
  elseif(TARGET fltk)
    set(PH_FLTK_LIBS fltk_images fltk)
    if(FLTK_INCLUDE_DIRS)
      set(PH_FLTK_INCLUDES ${FLTK_INCLUDE_DIRS})
    endif()
  else()
    set(FLTK_SKIP_OPENGL ON)
    set(FLTK_SKIP_FORMS ON)
    set(FLTK_SKIP_FLUID ON)
    find_package(FLTK REQUIRED)
    set(PH_FLTK_INCLUDES ${FLTK_INCLUDE_DIR})
    set(PH_FLTK_LIBS ${FLTK_LIBRARIES})
  endif()
endif()


# --------------------------------------------------------------------- applicazione
add_executable(photoHelper WIN32
  src/main.cpp
  src/ui/DockPanel.cpp
  src/ui/EquipmentCatalog.cpp
  src/ui/Icons.cpp
  src/ui/ImageCache.cpp
  src/ui/LibraryEditor.cpp
  src/ui/MainWindow.cpp
  src/ui/PalettePanel.cpp
  src/ui/PropertiesPanel.cpp
  src/ui/ResultsPanel.cpp
  src/ui/SceneCanvas.cpp
  src/ui/ShotPreviewWindow.cpp
  src/ui/PersonalTrainingWindow.cpp
  src/ui/CameraPreviewBox.cpp
  src/ui/AssistantWindow.cpp
  src/ui/Theme.cpp
)
if(WIN32)
  target_sources(photoHelper PRIVATE resources/photoHelper.rc)
  # FLTK 1.3 riconosce Windows dalla macro WIN32, che in modalità C++ standard non è predefinita.
  target_compile_definitions(photoHelper PRIVATE WIN32)
endif()
target_include_directories(photoHelper PRIVATE src)
target_include_directories(photoHelper SYSTEM PRIVATE ${PH_FLTK_INCLUDES})
target_link_libraries(photoHelper PRIVATE photohelper_core ${PH_FLTK_LIBS} Threads::Threads)
if(UNIX AND NOT APPLE)
  # fl_create_offscreen di FLTK 1.3 chiama direttamente Xlib.
  find_package(X11 REQUIRED)
  target_link_libraries(photoHelper PRIVATE X11::X11)
endif()
if(MINGW)
  target_link_options(photoHelper PRIVATE -static -static-libgcc -static-libstdc++)
endif()
if(MSVC)
  target_compile_options(photoHelper PRIVATE /W4 /utf-8)
else()
  target_compile_options(photoHelper PRIVATE -Wall -Wextra)
endif()

install(TARGETS photoHelper RUNTIME DESTINATION bin)

# --------------------------------------------------------------------- test
if(PHOTOHELPER_BUILD_TESTS)
  enable_testing()
  add_executable(photohelper_tests tests/test_main.cpp)
  target_link_libraries(photohelper_tests PRIVATE photohelper_core)
  target_compile_definitions(photohelper_tests PRIVATE PHOTOHELPER_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  if(MINGW)
    target_link_options(photohelper_tests PRIVATE -static)
  endif()
  add_test(NAME engine COMMAND photohelper_tests)
endif()

# --------------------------------------------------------------------- dataset per il modello locale
# Genera le scene di addestramento del modello llama.cpp dalle risposte del motore a regole.
option(PHOTOHELPER_BUILD_TOOLS "Compila gli strumenti (generatore del dataset AI)" ON)
if(PHOTOHELPER_BUILD_TOOLS)
  add_executable(photohelper_dataset tools/make_dataset.cpp)
  target_link_libraries(photohelper_dataset PRIVATE photohelper_core)
endif()
