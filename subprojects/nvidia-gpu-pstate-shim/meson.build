# nvidia-gpu-pstate-shim
# ----------------------
# Generated-at-build-time shim for the OEM NVIDIA GPU D-Bus interfaces
#   com.nvidia.Gpu.PState
#   com.nvidia.Gpu.DriverState
#
# Why this shim exists:
#   The CI docker image's phosphor-dbus-interfaces (PDI) package predates
#   PDI MR !1870 (develop) / !1844 (release) and therefore does not yet
#   publish the two OEM YAMLs above. Consuming nsmd code requires the
#   `<com/nvidia/Gpu/{PState,DriverState}/server.hpp>` sdbusplus bindings.
#
#   Pulling the full PDI tree in as a meson subproject cold-builds ~500
#   interfaces (~90 min) and routinely exceeds the Jenkins 2 h timeout on
#   merge-request-ci. This shim bypasses that by regenerating ONLY the two
#   missing interfaces (seconds), while leaving the parent nsmd project to
#   consume the rest of PDI from the prebuilt system package via
#   dependency('phosphor-dbus-interfaces').
#
# REMOVAL:
#   Delete this subproject and the corresponding `subproject(...)` call /
#   `nvidia_gpu_pstate_shim` dep entry in ../../meson.build once PDI !1870
#   (develop) and PDI !1844 (release) have merged. At that point the system
#   PDI will carry both YAMLs, and the shim becomes redundant.
project(
    'nvidia-gpu-pstate-shim',
    'cpp',
    meson_version: '>=1.1.1',
    default_options: ['buildtype=debugoptimized', 'cpp_std=c++23'],
    version: '0.1',
)

# sdbusplus provides the runtime + the sdbus++ / sdbus++-gen-meson tools.
# We rely on the parent project's sdbusplus resolution (system or subproject)
# rather than pulling an independent copy here.
sdbusplus_dep = dependency('sdbusplus')
sdbusplusplus_prog = find_program('sdbus++', native: true)
sdbuspp_gen_meson_prog = find_program('sdbus++-gen-meson', native: true)
sdbusplusplus_depfiles = files()
if sdbusplus_dep.type_name() == 'internal'
    sdbusplusplus_depfiles = subproject('sdbusplus').get_variable(
        'sdbusplusplus_depfiles',
    )
endif

# Each interface regenerates into gen/com/nvidia/Gpu/<iface>/{common,server,
# server.cpp,aserver,client}.hpp — the same layout a full PDI build would
# produce, so consumers can keep using the stock include paths unchanged.
generated_sources = []
subdir('gen/com/nvidia/Gpu/PState')
subdir('gen/com/nvidia/Gpu/DriverState')

# Split the custom_target outputs into headers (propagated via the dep) and
# .cpp sources (compiled into the shim library).
generated_headers = []
generated_cpp = []
foreach s : generated_sources
    foreach f : s.to_list()
        if f.full_path().endswith('.hpp')
            generated_headers += f
        else
            generated_cpp += f
        endif
    endforeach
endforeach

nvidia_gpu_pstate_shim_lib = static_library(
    'nvidia_gpu_pstate_shim',
    generated_cpp,
    implicit_include_directories: false,
    include_directories: include_directories('gen'),
    dependencies: sdbusplus_dep,
)

nvidia_gpu_pstate_shim_dep = declare_dependency(
    sources: generated_headers,
    include_directories: include_directories('gen'),
    link_with: nvidia_gpu_pstate_shim_lib,
    dependencies: sdbusplus_dep,
)
