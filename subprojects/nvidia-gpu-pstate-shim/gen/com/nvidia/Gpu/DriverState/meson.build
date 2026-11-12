# Generated-at-build-time shim target for com.nvidia.Gpu.DriverState.
# See ../../../../../meson.build for rationale and removal instructions.
generated_sources += custom_target(
    'com/nvidia/Gpu/DriverState__cpp'.underscorify(),
    input: ['../../../../../yaml/com/nvidia/Gpu/DriverState.interface.yaml'],
    output: [
        'common.hpp',
        'server.hpp',
        'server.cpp',
        'aserver.hpp',
        'client.hpp',
    ],
    depend_files: sdbusplusplus_depfiles,
    command: [
        sdbuspp_gen_meson_prog,
        '--command',
        'cpp',
        '--output',
        meson.current_build_dir(),
        '--tool',
        sdbusplusplus_prog,
        '--directory',
        meson.current_source_dir() / '../../../../../yaml',
        'com/nvidia/Gpu/DriverState',
    ],
    build_by_default: true,
)
