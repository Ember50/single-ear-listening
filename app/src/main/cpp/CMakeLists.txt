cmake_minimum_required(VERSION 3.22.1)
project(SingleEarListening)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(oboe REQUIRED CONFIG)

# RNNoise (BSD-3-Clause, xiph/rnnoise) — 48 kHz / 480-sample frames
add_library(rnnoise STATIC
        third_party/rnnoise/src/celt_lpc.c
        third_party/rnnoise/src/kiss_fft.c
        third_party/rnnoise/src/pitch.c
        third_party/rnnoise/src/rnn.c
        third_party/rnnoise/src/rnn_data.c
        third_party/rnnoise/src/denoise.c
)
target_include_directories(rnnoise
        PUBLIC third_party/rnnoise/include
        PRIVATE third_party/rnnoise/src
)
target_compile_options(rnnoise PRIVATE -O2 -Wno-unused-parameter -Wno-sign-compare)

add_library(singleear_engine SHARED
        JniBridge.cpp
        AudioEngine.cpp
        VoicePipeline.cpp
)
target_include_directories(singleear_engine PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(singleear_engine
        oboe::oboe
        rnnoise
        android
        log
)
