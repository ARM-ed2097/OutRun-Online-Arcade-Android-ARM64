# outrun patch (j, 2026-12-17): ncnn runs the AI texture upscaler (src/ai_upscale.cpp) on the GPU through Vulkan (its
# own loader: no Vulkan SDK to build), or on the CPU without one. Static, with only the layers the model and ncnn's
# own convolution code use. Same set-up as the Breakdown port (sdk/cmake/XbeRecomp.cmake there).
set(NCNN_VULKAN ON CACHE BOOL "" FORCE)
set(NCNN_SIMPLEVK ON CACHE BOOL "" FORCE)
set(NCNN_SHARED_LIB OFF CACHE BOOL "" FORCE)
set(NCNN_BUILD_WITH_STATIC_CRT OFF CACHE BOOL "" FORCE)
set(NCNN_OPENMP OFF CACHE BOOL "" FORCE)
set(NCNN_INT8 OFF CACHE BOOL "" FORCE)
set(NCNN_BF16 OFF CACHE BOOL "" FORCE)
set(NCNN_PIXEL_DRAWING OFF CACHE BOOL "" FORCE)
foreach(opt NCNN_BUILD_TOOLS NCNN_BUILD_EXAMPLES NCNN_BUILD_BENCHMARK NCNN_BUILD_TESTS NCNN_PYTHON NCNN_INSTALL_SDK)
    set(${opt} OFF CACHE BOOL "" FORCE)
endforeach()
set(OUTRUN_NCNN_UNUSED_LAYERS
    absval argmax batchnorm bias bnll deconvolution dropout eltwise embed exp log lrn memorydata mvn pooling
    power prelu proposal reduction roipooling scale slice spp tanh threshold tile rnn lstm unaryop squeeze
    expanddims normalize permute priorbox detectionoutput interp deconvolutiondepthwise shufflechannel
    instancenorm reorg yolodetectionoutput quantize dequantize yolov3detectionoutput psroipooling roialign
    requantize selu deepcopy statisticspooling groupnorm layernorm softplus gru multiheadattention gelu
    pooling1d convolutiondepthwise1d convolution3d convolutiondepthwise3d pooling3d matmul deconvolution1d
    deconvolutiondepthwise1d deconvolution3d deconvolutiondepthwise3d einsum deformableconv2d glu fold unfold
    gridsample cumulativesum copyto erf diag celu shrink rmsnorm spectrogram inversespectrogram flip sdpa
    rotaryembed)
foreach(layer ${OUTRUN_NCNN_UNUSED_LAYERS})
    set(WITH_LAYER_${layer} OFF CACHE BOOL "" FORCE)
endforeach()
include(FetchContent)
if(OUTRUN_NCNN_SOURCE)  # a local checkout of the same tag (offline builds)
    FetchContent_Declare(ncnn SOURCE_DIR ${OUTRUN_NCNN_SOURCE})
else()
    FetchContent_Declare(ncnn GIT_REPOSITORY https://github.com/Tencent/ncnn.git GIT_TAG 20261020 GIT_SHALLOW TRUE
                         GIT_SUBMODULES glslang)
endif()
# Linux / macOS: position-independent like the other static parts of the game (ncnn and its glslang libraries).
set(OUTRUN_NCNN_SAVED_PIC ${CMAKE_POSITION_INDEPENDENT_CODE})
if(NOT WIN32)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
endif()
FetchContent_MakeAvailable(ncnn)
set(CMAKE_POSITION_INDEPENDENT_CODE ${OUTRUN_NCNN_SAVED_PIC})
