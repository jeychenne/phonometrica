# Headless statistics host (MIGRATION_NOTES step 4b): the phon/analysis layer plus a script
# host (phon_stats) that registers the statistics natives and runs .phon files. It is the
# headless test runner for test/statistics (Debug fits through the GUI binary take hours).
#
# Include-order contract (load-bearing):
#   1. shim/            — shadows <phon/application/data_table.hpp> with the headless table
#   2. repository root  — the app's phon/*.hpp forwarders (phon/error.hpp's error(...) helper
#                         in particular), the engine's <phon/engine/...> headers they resolve
#                         onto, <phon/analysis/...>, <phon/utils/matrix.hpp>, vendored
#                         Eigen/LBFGSpp
# Since A8 the engine lives under the repository root too, so this is one root, not two.
# The one remaining shim is the headless DataTable: the real one derives from
# Document/Element and would drag the entire VFS, project and audio layer into this target
# (MIGRATION_NOTES "A6").

add_executable(phon_stats
    main.cpp
    bindings.cpp
    data_table.cpp
    printers.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/formula.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/formula_engine.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/speech_utils.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/fitting.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/mixed_model.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/regression.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/smooth.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/statistics.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/bayesian.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/model_comparison.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/export_r.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/export_stan.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/predict.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/emmeans.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/collinearity.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/posthoc_text.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/scaled_residuals.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/posterior_predictive.cpp
    ${CMAKE_SOURCE_DIR}/phon/analysis/sampling.cpp
    ${CMAKE_SOURCE_DIR}/phon/utils/matrix.cpp
    ${CMAKE_SOURCE_DIR}/phon/utils/atomic_file.cpp
)

target_include_directories(phon_stats BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/phon/third_party # bare <Eigen/Dense> includes in the analysis layer
)

target_link_libraries(phon_stats PRIVATE phon_engine)
# The samplers, the scaled residuals and the posterior predictive check are computed without fused multiply-adds, so that
# a seed gives the same draws on every processor (phon/analysis/sampling.hpp; the same flags in the top-level
# CMakeLists.txt).
if(NOT MSVC)
    set_source_files_properties(${CMAKE_SOURCE_DIR}/phon/analysis/sampling.cpp
                                ${CMAKE_SOURCE_DIR}/phon/analysis/scaled_residuals.cpp
                                ${CMAKE_SOURCE_DIR}/phon/analysis/posterior_predictive.cpp
                                PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()
set_target_properties(phon_stats PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ctest case family_numerics (audit A1-F3, A1-F7, A1-F8): the pointwise functions of phon/analysis/family.hpp against
# high-precision references (test/data/family_numerics, from test/statistics/frequentist/gen_reference_family_numerics.R).
# Excluded from a plain build; the test build_test_binaries builds it (see the top-level CMakeLists.txt).
add_executable(test_family_numerics EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/test_family_numerics.cpp)
target_include_directories(test_family_numerics BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/phon/third_party
)
target_link_libraries(test_family_numerics PRIVATE phon_engine)
set_target_properties(test_family_numerics PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ctest case prior_density (fix batch 16, audit A5a-F1): the density of the fixed-effect prior of Bayesian fits
# (FixedEffectPrior in phon/analysis/prior.hpp). Excluded from a plain build; build_test_binaries builds it.
add_executable(test_prior_density EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/test_prior_density.cpp)
target_include_directories(test_prior_density BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/phon/third_party
)
target_link_libraries(test_prior_density PRIVATE phon_engine)
set_target_properties(test_prior_density PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ctest case psis (fix batch 22, audit A6-F2): PSIS-LOO and the pointwise p_WAIC (phon/analysis/psis.hpp, waic.hpp)
# against the R package loo. Excluded from a plain build; build_test_binaries builds it.
add_executable(test_psis EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/test_psis.cpp)
target_include_directories(test_psis BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/phon/third_party
)
target_link_libraries(test_psis PRIVATE phon_engine)
set_target_properties(test_psis PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ctest case component_covariances (fix batch 23b): the covariances kept in the posterior of Bayesian GAMs
# (phon/analysis/component_covariances.hpp). Excluded from a plain build; build_test_binaries builds it.
add_executable(test_component_covariances EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/test_component_covariances.cpp)
target_include_directories(test_component_covariances BEFORE PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/phon/third_party
)
set_target_properties(test_component_covariances PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)

# ctest case sampling_streams (audit A8-F10): the random streams and samplers of phon/analysis/sampling.hpp (fixed
# draws, moments, the standard's value of std::mt19937_64). Excluded from a plain build; build_test_binaries builds it.
add_executable(test_sampling EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/tools/test_sampling.cpp
               ${CMAKE_SOURCE_DIR}/phon/analysis/sampling.cpp)
target_include_directories(test_sampling BEFORE PRIVATE ${CMAKE_SOURCE_DIR})
set_target_properties(test_sampling PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
