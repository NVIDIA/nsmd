# SPDX-License-Identifier: Apache-2.0
# Compile and exercise codec-free Store/Worker paths in ordinary CI even when
# STEL is disabled in the daemon. Archive cases explicitly skip without zstd.
test(
    'stel_store_test',
    executable(
        'stel_store_test',
        'stel_store_test.cpp',
        '../stel_store.cpp',
        '../stel_archive.cpp',
        include_directories: ['.', '..'],
        dependencies: stel_deps + [gtest, gmock],
        link_args: [
        '-Wl,--wrap=fdatasync',
        '-Wl,--wrap=fsync',
        '-Wl,--wrap=lstat',
        '-Wl,--wrap=lstat64',
    ],
    ),
)
test(
    'stel_worker_test',
    executable(
        'stel_worker_test',
        'stel_worker_test.cpp',
        '../stel_worker.cpp',
        '../stel_store.cpp',
        '../stel_archive.cpp',
        include_directories: ['.', '..'],
        dependencies: stel_deps + [gtest],
    ),
    timeout: 120,
)

# Reaper ownership/error paths do not execute the archive codec and are
# compiled in ordinary CI even when the production feature is disabled.
test(
    'stel_worker_fault_test',
    executable(
        'stel_worker_fault_test',
        'stel_worker_fault_test.cpp',
        '../stel_worker.cpp',
        '../stel_store.cpp',
        '../stel_archive.cpp',
        include_directories: ['.', '..'],
        dependencies: stel_deps + [gtest],
        link_args: [
            '-Wl,--wrap=sd_event_add_time',
            '-Wl,--wrap=sd_event_source_unref',
            '-Wl,--wrap=sd_event_source_set_enabled',
            '-Wl,--wrap=sd_event_now',
            '-Wl,--wrap=sd_event_source_set_time',
            '-Wl,--wrap=sd_event_add_child',
            '-Wl,--wrap=waitpid',
            '-Wl,--wrap=kill',
        ],
    ),
    timeout: 30,
)

if get_option('stel-recorder').enabled()
    executable(
        'stel-manager-test',
        '../stel_manager.cpp',
        cpp_args: ['-DSTEL_RECORDER_TEST_CONFIG'],
        include_directories: ['..'],
        link_with: stel_archive,
        dependencies: stel_deps + [sdbusplus, phosphor_dbus_interfaces],
    )
endif
