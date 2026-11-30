# SPDX-License-Identifier: Apache-2.0

stel_deps = [
    dependency('boost'),
    dependency('libsystemd'),
    phosphor_logging,
    nlohmann_json,
]
if get_option('stel-recorder').enabled()
    stel_config = configuration_data()
    foreach option : [
        'STEL_STORE_PATH',
        'STEL_REQUIRED_MOUNT',
        'STEL_DUMP_REQUIRED_MOUNT',
        'STEL_FDR_TELEMETRY_RECLAIM_HELPER',
    ]
        stel_config.set_quoted(option, get_option(option))
    endforeach
    foreach option : [
        'STEL_HISTORY_BYTES',
        'STEL_DUMP_MAX_SIZE',
        'STEL_HIGH_WATER_BYTES',
        'STEL_SEGMENT_BYTES',
        'STEL_FILESYSTEM_RESERVE_BYTES',
    ]
        stel_config.set(option, get_option(option))
    endforeach
    configure_file(output: 'stel-config.h', configuration: stel_config)

    stel_archive = static_library(
        'stel-archive',
        'stel_store.cpp',
        'stel_archive.cpp',
        'stel_worker.cpp',
        dependencies: stel_deps,
    )
    stel_manager_install_dir = get_option('libexecdir') / 'nsmd'
    executable(
        'stel-manager',
        'stel_manager.cpp',
        link_with: stel_archive,
        dependencies: stel_deps + [sdbusplus, phosphor_dbus_interfaces],
        install: true,
        install_dir: stel_manager_install_dir,
    )
    executable(
        'stel-dump-tool',
        'stel_dump_tool.cpp',
        link_with: stel_archive,
        dependencies: [sdbusplus, phosphor_dbus_interfaces],
        install: true,
    )
    configure_file(
        input: 'stel-manager.service.in',
        output: 'stel-manager.service',
        configuration: {
            'STEL_MANAGER_PATH': get_option('prefix') / stel_manager_install_dir / 'stel-manager',
        },
        install: true,
        install_dir: systemd_system_unit_dir,
    )
    install_data(
        'com.nvidia.STEL.Manager.conf',
        install_dir: get_option('datadir') / 'dbus-1' / 'system.d',
    )
endif
if get_option('tests').enabled()
    subdir('test')
endif
