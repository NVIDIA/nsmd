# nvidia-gpu-pstate-shim
# ----------------------
# Vendored sdbusplus bindings for the two OEM NVIDIA GPU D-Bus interfaces
#   com.nvidia.Gpu.PState
#   com.nvidia.Gpu.DriverState
#
# WHY VENDORED:
#   The CI docker image's phosphor-dbus-interfaces (PDI) package predates
#   PDI MR !1870 (develop) / !1844 (release) and therefore does not yet
#   publish the two OEM YAMLs above. Consuming nsmd code requires the
#   `<com/nvidia/Gpu/{PState,DriverState}/{common,server,aserver,client}.hpp>`
#   sdbusplus bindings.
#
#   Options we evaluated:
#     a. Force the full PDI as a meson subproject via wrap — cold-builds
#        ~500 generated interfaces, ~90 min CI, hits Jenkins 2 h timeout.
#     b. Build just the two YAMLs as a shim subproject with a
#        custom_target(sdbus++-gen-meson, ...) — failed at meson configure
#        time in CI because the sdbusplus subproject wrap's
#        `[provide] program_names = sdbus++, sdbus++-gen-meson` fallback
#        does not reliably activate when find_program() is called from
#        within a subproject.
#     c. Vendor the sdbus++-generated artifacts in-tree  <-- chosen
#        Pre-generated once with the PDI !1870 YAML (byte-identical to
#        PDI !1844 — verified via `diff` between the two MR heads), checked
#        in verbatim. Compile time is just two .cpp files — seconds.
#
# FILES:
#   gen/com/nvidia/Gpu/{PState,DriverState}/{common,server,aserver,client}.hpp
#   gen/com/nvidia/Gpu/{PState,DriverState}/server.cpp
#   All ten files are the unmodified sdbus++ output for the matching
#   `.interface.yaml` on PDI MR !1870 head
#   (phosphor-dbus-interfaces SHA 32e442c21a1ba655a65e2636a5f8e2b77364070f,
#    equivalent to PDI MR !1844 SHA 71f993b4c642ed2bde06dd8078293c247b070d14
#    on the release-branch PDI — the two MRs land the same YAML on
#    different base branches).
#   Each file carries the sdbus++ "Generated file; do not modify."
#   banner at its top.
#
# REGENERATION (not expected during this MR's lifetime):
#   If the upstream YAMLs change before PDI !1870 / !1844 land, regenerate:
#     $ cd <PDI-checkout>
#     $ for i in PState DriverState; do
#         subprojects/sdbusplus/tools/sdbus++-gen-meson \
#             --command cpp \
#             --output <nsmd-checkout>/subprojects/nvidia-gpu-pstate-shim/gen/com/nvidia/Gpu/$i \
#             --tool subprojects/sdbusplus/tools/sdbus++ \
#             --directory yaml \
#             com/nvidia/Gpu/$i
#       done
#
# REMOVAL:
#   Once PDI !1870 (develop) / !1844 (release) land upstream, the system
#   PDI shipped in the CI docker image will carry both interfaces and this
#   entire subproject becomes dead code. Delete the whole directory plus
#   the `nvidia_gpu_pstate_shim*` lines in ../../meson.build and the
#   `nvidia-gpu-pstate-shim` lines in ../../.gitignore.
project(
    'nvidia-gpu-pstate-shim',
    'cpp',
    meson_version: '>=1.1.1',
    default_options: ['cpp_std=c++23'],
    version: '0.1',
)

# sdbusplus provides the runtime types (bus_t, sdbusplus::exception, etc).
# nlohmann_json is referenced by the sdbus++-generated server.cpp for
# property-value variant serialization.
sdbusplus_dep = dependency('sdbusplus')
nlohmann_json_dep = dependency('nlohmann_json')

# Static lib of just the two interface implementations. No sdbus++ /
# sdbus++-gen-meson invocation at build time — everything is vendored.
nvidia_gpu_pstate_shim_lib = static_library(
    'nvidia_gpu_pstate_shim',
    files(
        'gen/com/nvidia/Gpu/DriverState/server.cpp',
        'gen/com/nvidia/Gpu/PState/server.cpp',
    ),
    implicit_include_directories: false,
    include_directories: include_directories('gen'),
    dependencies: [sdbusplus_dep, nlohmann_json_dep],
)

nvidia_gpu_pstate_shim_dep = declare_dependency(
    include_directories: include_directories('gen'),
    link_with: nvidia_gpu_pstate_shim_lib,
    dependencies: [sdbusplus_dep, nlohmann_json_dep],
)
