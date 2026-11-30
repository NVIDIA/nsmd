# nsmEvent tests now use nsmd_test
# nsmEvent subdir is ALWAYS compiled into nsmd_test (core functionality)
# All sources already compiled into nsmd_test, no need to recompile

tests = [
    'nsmEvent_test',
    'nsmXIDEvent_test',
    'nsmGPIOStateChangeEvent_test',
    'nsmEvent_dump_test',
    'nsmLongRunningEvent_test',
    'nsmLongRunningEventHandler_test',
    'nsmFabricManagerStateEvent_test',
    'nsmThresholdEvent_test',
    'nsmResetRequiredEvent_test',
    'nsmRediscoveryEvent_test',
    'nsmRuntimeISTCompleteEvent_test',
    'nsmEventInfoBranch_test',
    'nsmEventBranch_test',
    'nsmRediscoveryEventBranch_test',
    'nsmEnforcedPowerLimitEvent_test',
]

if include_all_events or include_event_list.contains('event-logger')
    tests += ['nsmEventLoggerEvent_test']

    # nsmd_base is compiled with coroutine-elision macros for b_coverage.
    # Async lifetime and submission assertions require the real coroutine ABI.
    if not get_option('b_coverage')
        recorder_async_test = executable(
            'nsmEventLoggerAsync_test',
            'nsmEventLoggerAsync_test.cpp',
            '../../../common/dBusHandler.cpp',
            '../../socketIo.cpp',
            implicit_include_directories: false,
            include_directories: [
                '.',
                '..',
                '../..',
                '../../..',
                '../../../common',
                '../../../libnsm',
                '../../../requester',
                '../../../dot',
                '../../test',
            ],
            link_with: [nsmd_base],
            link_args: dynamic_linker,
            cpp_args: ['-UCOVERAGE_DISABLE_COROUTINES'],
            dependencies: [deps, gtest, gmock],
        )
        test(
            'nsmEventLoggerAsync_test',
            find_program('dbus-run-session', native: true),
            args: ['--', recorder_async_test],
            env: ['NSMD_ASYNC_TEST_PRIVATE_BUS=1'],
            workdir: meson.current_source_dir(),
            timeout: 60,
        )
    endif
endif

foreach t : tests
    test(
        t,
        executable(
            t.underscorify(),
            t + '.cpp',
            implicit_include_directories: false,
            include_directories: ['.', '..'],
            link_args: dynamic_linker,
            dependencies: tests_deps,
        ),
        workdir: meson.current_source_dir(),
    )
endforeach
