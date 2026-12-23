# Not a test: draws the cover's clock band and pet over captured frames
# (CoverSim.cpp). ulp/ is plain C, built as C as the ULP builds it.
enable_language(C)
add_executable(DyadinkCoverSim
  CoverSim.cpp
  ${REPO_ROOT}/ulp/clock_band.c
  ${REPO_ROOT}/ulp/pet.c
)
target_include_directories(DyadinkCoverSim PRIVATE ${REPO_ROOT}/src ${REPO_ROOT}/src/dyadink ${REPO_ROOT}/ulp)
