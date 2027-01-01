cmake_minimum_required(VERSION 3.22)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" SYNTHYBOYEQ_VERSION LIMIT_COUNT 1)
project(SynthyBoyEQ VERSION ${SYNTHYBOYEQ_VERSION} LANGUAGES CXX)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
 add_compile_options(-ffp-contract=off -fno-math-errno)
endif()
include(CTest)
add_subdirectory(modules/Biquad)
add_subdirectory(modules/BellFilter)
add_subdirectory(modules/LowCutFilter)
add_subdirectory(modules/HighCutFilter)
add_subdirectory(modules/NotchFilter)
add_subdirectory(modules/BandPassFilter)
add_subdirectory(modules/AllPassFilter)
add_subdirectory(modules/LowShelfFilter)
add_subdirectory(modules/HighShelfFilter)
add_subdirectory(modules/ParameterSmoother)
add_subdirectory(modules/EnvelopeFollower)
add_subdirectory(modules/PhaseCorrelation)
add_subdirectory(modules/StereoProcessing)
add_subdirectory(modules/StereoWidth)
add_subdirectory(modules/FFT)

add_subdirectory(modules/TiltShelfFilter)

add_subdirectory(modules/FractionalSlope)
add_subdirectory(modules/FlatTiltFilter)
add_subdirectory(modules/ParametricEQ)

add_subdirectory(modules/LevelMeter)

add_subdirectory(modules/SpectrumAnalyzer)
add_subdirectory(modules/RTAAnalyzer)
add_subdirectory(modules/SpectrogramAnalyzer)
add_subdirectory(modules/WaterfallAnalyzer)
add_subdirectory(modules/Goniometer)
add_subdirectory(modules/StereoAnalyzer)

add_subdirectory(modules/DynamicsGainComputer)

add_subdirectory(modules/LookaheadBuffer)

add_subdirectory(modules/SidechainDetector)
add_subdirectory(modules/DynamicEQ)

add_subdirectory(modules/StereoBalance)

add_subdirectory(modules/Dither)
add_subdirectory(modules/LoudnessMeter)
add_subdirectory(modules/AutoGain)
add_subdirectory(modules/Limiter)
add_subdirectory(modules/OutputProcessing)


add_subdirectory(modules/Oversampling)

add_subdirectory(modules/CharacterProcessing)

add_subdirectory(modules/PhaseProcessing)

add_subdirectory(modules/SpectralDynamics)

add_subdirectory(modules/EQMatch)

add_subdirectory(modules/PresetsAutomation)

add_subdirectory(modules/Interaction)

add_subdirectory(modules/InstanceManagement)

add_subdirectory(plugin/ParameterRegistry)
add_subdirectory(plugin/SignalChain)
add_subdirectory(plugin/EQEngine)
add_subdirectory(plugin/PluginState)
add_subdirectory(plugin/PresetManager)
add_executable(eq-inspect tools/eq-inspect/main.cpp)
target_link_libraries(eq-inspect PRIVATE EQEngine)
add_executable(eq-report tools/eq-report.cpp)
target_link_libraries(eq-report PRIVATE PresetManager EQEngine)
if(BUILD_TESTING)
 # Runs the report tool; the rows themselves are judged by tools/eq-report.sh.
 add_test(NAME EQReport COMMAND eq-report --report --section stages)
endif()
add_subdirectory(platform/MPC/UI/Components/GPU/EQCurveDisplay)

if(BUILD_TESTING)
 add_executable(test_AnalyzerMatchWorkflow integration/tests/AnalyzerMatchWorkflow.cpp)
 target_link_libraries(test_AnalyzerMatchWorkflow PRIVATE EQEngine EQMatch)
 add_test(NAME AnalyzerMatchWorkflow COMMAND test_AnalyzerMatchWorkflow)
endif()

if(BUILD_TESTING)
 add_executable(test_Realtime20 integration/tests/Realtime20.cpp plugin/EQEngine/tests/AllocationProbe.cpp)
 target_include_directories(test_Realtime20 PRIVATE plugin/EQEngine/tests)
 target_link_libraries(test_Realtime20 PRIVATE PresetManager EQEngine)
 add_test(NAME Realtime20 COMMAND test_Realtime20)
endif()

add_subdirectory(platform/MPC/UI/Components/GPU/SpectrumDisplay)
option(SYNTHYBOY_ENABLE_UPSTREAM_REUSE "Explicitly enable local upstream source contract validation (license review required)" OFF)
set(SYNTHYBOY_UPSTREAM_DIR "" CACHE PATH "Local SynthyBoy checkout at the audited revision")
if(SYNTHYBOY_ENABLE_UPSTREAM_REUSE)
 if(NOT EXISTS "${SYNTHYBOY_UPSTREAM_DIR}/shell-mpc/overlay/gpu/scene.h")
  message(FATAL_ERROR "Set SYNTHYBOY_UPSTREAM_DIR to the reviewed local upstream checkout")
 endif()
 find_package(Git REQUIRED)
 file(READ "${CMAKE_CURRENT_SOURCE_DIR}/platform/MPC/UI/Compatibility/upstream.json" _upstream)
 string(JSON _expected GET "${_upstream}" commit)
 execute_process(COMMAND "${GIT_EXECUTABLE}" -C "${SYNTHYBOY_UPSTREAM_DIR}" rev-parse HEAD OUTPUT_VARIABLE _actual OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _git_status)
 if(NOT _git_status EQUAL 0 OR NOT _actual STREQUAL _expected)
  message(FATAL_ERROR "Upstream commit does not match the reviewed pin")
 endif()
 if(BUILD_TESTING)
  add_executable(test_UpstreamSceneContract integration/tests/UpstreamSceneContract.cpp)
  target_include_directories(test_UpstreamSceneContract PRIVATE "${SYNTHYBOY_UPSTREAM_DIR}")
  target_link_libraries(test_UpstreamSceneContract PRIVATE EQCurveDisplay SpectrumDisplay)
  add_test(NAME UpstreamSceneContract COMMAND test_UpstreamSceneContract)
 endif()
endif()

if(BUILD_TESTING)
 add_executable(test_Automation21 integration/tests/Automation21.cpp plugin/EQEngine/tests/AllocationProbe.cpp)
 target_include_directories(test_Automation21 PRIVATE plugin/EQEngine/tests)
 target_link_libraries(test_Automation21 PRIVATE PresetManager EQEngine)
 add_test(NAME Automation21 COMMAND test_Automation21)
endif()

add_subdirectory(platform/MPC/SDKAdapter)
