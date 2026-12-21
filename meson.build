project(
    'libnsm',
    ['c', 'cpp'],
    version: '0.1',
    meson_version: '>=1.1.1',
    default_options: ['warning_level=3', 'werror=true', 'cpp_std=c++23'],
)

# gcc's static analyzer follows every error path, so a malloc or FILE
# stream that is not released fails the build. Other reports are only
# warnings for now.
fanalyzer_cc = meson.get_compiler('c')
if fanalyzer_cc.get_id() == 'gcc' and fanalyzer_cc.has_argument('-fanalyzer')
    add_project_arguments(
        '-fanalyzer',
        fanalyzer_cc.get_supported_arguments(
            '-Wno-error=analyzer-possible-null-dereference',
            '-Wno-error=analyzer-null-dereference',
            '-Wno-error=analyzer-out-of-bounds',
            '-Wno-error=analyzer-deref-before-check',
            '-Wno-error=analyzer-fd-leak',
            '-Wno-error=analyzer-infinite-loop',
            '-Wno-error=analyzer-shift-count-overflow',
            '-Wno-error=analyzer-shift-count-negative',
            '-Wno-error=analyzer-allocation-size',
            '-Wno-error=analyzer-null-argument',
            '-Wno-error=analyzer-possible-null-argument',
        ),
        language: 'c',
    )
endif

# Enable support for the C++ coroutines extension (gcc only; clang has it
# built in and rejects the flag)
if meson.get_compiler('cpp').get_id() == 'gcc'
    add_project_arguments('-fcoroutines', language: ['cpp'])
endif

# clang with warning_level=3 and werror flags code that builds clean with gcc
if meson.get_compiler('cpp').get_id() == 'clang'
    add_project_arguments(
        '-Wno-gnu-zero-variadic-macro-arguments',
        '-Wno-defaulted-function-deleted',
        '-Wno-unused-private-field',
        '-Wno-keyword-macro',
        '-Wno-unused-lambda-capture',
        '-Wno-missing-braces',
        # pre-existing findings: keep them as warnings, other categories
        # still fail the build
        '-Wno-error=inconsistent-missing-override',
        '-Wno-error=unused-const-variable',
        '-Wno-error=unused-function',
        '-Wno-error=absolute-value',
        '-Wno-error=implicit-const-int-float-conversion',
        '-Wno-error=delete-non-abstract-non-virtual-dtor',
        '-Wno-error=address-of-packed-member',
        language: ['cpp'],
    )
endif

nlohmann_json = dependency('nlohmann_json')
sdbusplus = dependency('sdbusplus')
sdeventplus = dependency('sdeventplus')
phosphor_dbus_interfaces = dependency('phosphor-dbus-interfaces')
phosphor_logging = dependency('phosphor-logging')

tests_cpp_args = []
if get_option('tests').enabled()
    gtest = dependency(
        'gtest',
        main: true,
        disabler: true,
        required: false,
        version: '>=1.14.0',
    )
    gmock = dependency('gmock', disabler: true, required: false)
    if not gtest.found() or not gmock.found()
        googletest = import('cmake').subproject('googletest', required: true)
        gtest = declare_dependency(
            dependencies: [
                googletest.get_variable('gtest_dep'),
                googletest.get_variable('gtest_main_dep'),
            ],
        )
        gmock = googletest.get_variable('gmock_dep')
    endif
    gtest = gtest.as_system('system')
    gmock = gmock.as_system('system')

    # Mocking coroutines for building coverage reports
    if get_option('b_coverage')
        tests_cpp_args = [
            '-DCOVERAGE_DISABLE_COROUTINES',
            '-Dco_return=return',
            '-Dco_await=',
        ]
    endif
endif

if get_option('system-guid').enabled()
    add_project_arguments('-DENABLE_SYSTEM_GUID', language: ['cpp', 'c'])
endif

if get_option('strict-overrides').enabled()
    add_project_arguments('-DNSM_STRICT_OVERRIDES', language: ['cpp', 'c'])
endif

add_project_arguments(
    '-DNSM_FEATURE_YIELD_BUDGET_US=' + get_option('feature-yield-budget-us').to_string(),
    '-DNSM_FEATURE_YIELD_PRIORITY=' + get_option('feature-yield-priority').to_string(),
    language: ['cpp', 'c'],
)

if get_option('grace-spi-operations').enabled()
    add_project_arguments(
        '-DENABLE_GRACE_SPI_OPERATIONS',
        language: ['cpp', 'c'],
    )
endif

if get_option('grace-spi-operations-raw-debug-dump').enabled()
    add_project_arguments(
        '-DENABLE_GRACE_SPI_OPERATION_RAW_DEBUG_DUMP',
        language: ['cpp', 'c'],
    )
endif

cpp = meson.get_compiler('cpp')
if cpp.has_header('CLI/CLI.hpp')
    CLI11_dep = declare_dependency()
else
    CLI11_dep = dependency('CLI11')
endif

conf_data = configuration_data()
conf_data.set('SENSOR_POLLING_TIME', get_option('sensor-polling-time'))
conf_data.set('SENSOR_POLLING_TIME_GPM', get_option('sensor-polling-time-gpm'))
conf_data.set(
    'DEVICE_UPDATE_POST_PATCH_SLEEP_MS',
    get_option('device-update-post-patch-sleep'),
)
conf_data.set(
    'DEVICE_UPDATE_POST_PATCH_SLEEP_MAX_ITER',
    get_option('device-update-post-patch-sleep-iteration'),
)
conf_data.set('GPU_PWR_GD_GPIO', '"' + get_option('gpio-name') + '"')
conf_data.set(
    'SENSOR_POLLING_TIME_LONG_RUNNING',
    get_option('sensor-polling-time-long-running'),
)
conf_data.set('NUM_GPU_PER_MODULE', get_option('num-gpu-per-module'))
conf_data.set(
    'INSTANCE_ID_EXPIRATION_INTERVAL',
    get_option('instance-id-expiration-interval'),
)
conf_data.set(
    'NUMBER_OF_REQUEST_RETRIES',
    get_option('number-of-request-retries'),
)
conf_data.set(
    'SENSOR_PROGRESS_COUNTERS_DUMP_COUNT_THRESHOLD',
    get_option('sensor-progress-counters-dump-count-threshold'),
)
conf_data.set(
    'SENSOR_PROGRESS_COUNTERS_DUMP_TIME_THRESHOLD',
    get_option('sensor-progress-counters-dump-time-threshold'),
)
conf_data.set(
    'SENSOR_PROGRESS_COUNTERS_MEMFD_SIZE',
    get_option('sensor-progress-counters-memfd-size'),
)
conf_data.set(
    'DISCOVERY_PROGRESS_COUNTERS_MEMFD_SIZE',
    get_option('discovery-progress-counters-memfd-size'),
)
conf_data.set('RESPONSE_TIME_OUT', get_option('response-time-out'))
conf_data.set('MCTP_SEND_TIMEOUT_MS', get_option('mctp-send-timeout'))
conf_data.set(
    'RESPONSE_TIME_OUT_LONG_RUNNING',
    get_option('response-time-out-long-running'),
)
conf_data.set('DEFAULT_RR_REFRESH_LIMIT_IN_MS', get_option('rr-refresh-limit'))
conf_data.set('FPGA_IDLE_RELEASE_MS', get_option('fpga-idle-release-ms'))
conf_data.set('FPGA_RENEW_AFTER_MS', get_option('fpga-renew-after-ms'))
conf_data.set('FPGA_PENDING_REPEATS', get_option('fpga-pending-repeats'))
conf_data.set_quoted('FPGA_EPOCH_PATH', get_option('fpga-epoch-path'))
conf_data.set(
    'ALLOWED_BUFFER_IN_MS',
    get_option('allowed-buffer-in-ms-for-polling'),
)
conf_data.set(
    'INACTIVE_SLEEP_TIME_IN_MS',
    get_option('inactive-sleep-time-in-ms'),
)
if get_option('progressCounter').enabled()
    conf_data.set('NVIDIA_PROGRESS_COUNTER', 0)
endif
if get_option('stanbyToDC').enabled()
    conf_data.set('NVIDIA_STANDBYTODC', 0)
endif
if get_option('reset-metrics').enabled()
    conf_data.set('NVIDIA_RESET_METRICS', 0)
endif

cx8_features = get_option('cx8-features')

if get_option('shmem').enabled() and not cx8_features
    conf_data.set('NVIDIA_SHMEM', 0)
endif

# NST streaming (producer contract v3). With -Dnst=enabled the installed
# nvidia-tal must carry the NST module (nst/definitions.hpp, the device
# read-out API) and phosphor-dbus-interfaces the Telemetry.Nst interfaces,
# or configure fails with the reason; with the default auto the feed is on
# when they do and off otherwise, so a CI image or a developer build turns
# NST on by installing a nvidia-tal built with the module. A platform
# recipe sets the option explicitly. Subproject dependencies (local builds)
# are built from source alongside and cannot be probed; they count as
# current.
nst_opt = get_option('nst')
nst_enabled = false
if nst_opt.allowed()
    nvidia_tal_nst = dependency('nvidia-tal', required: nst_opt.enabled())
    nst_missing = ''
    if not nvidia_tal_nst.found()
        nst_missing = 'nvidia-tal not found'
    elif nvidia_tal_nst.type_name() != 'internal'
        if not cpp.has_header(
            'nst/definitions.hpp',
            dependencies: nvidia_tal_nst,
        )
            nst_missing = 'the installed nvidia-tal was built without the NST module (nst/definitions.hpp)'
        elif not cpp.compiles(
            '''#include <tal.hpp>
            void probe(tal::nst::DeviceReadoutChanged cb, tal::nst::LoopPost post)
            { tal::TelemetryAggregator::onNstDeviceChanged(cb, post); }''',
            name: 'nvidia-tal has the NST device read-out API',
            dependencies: nvidia_tal_nst,
        )
            nst_missing = 'the installed nvidia-tal has no device read-out API (tal::TelemetryAggregator::onNstDeviceChanged); tal.hpp is older'
        elif not cpp.has_type(
            'tal::nst::DbusUnit',
            prefix: '#include <nst/types.hpp>',
            dependencies: nvidia_tal_nst,
        )
            nst_missing = 'the installed nvidia-tal is older than catalog revision 2026.12.21b: it does not convert a D-Bus property to the unit of its catalog row (tal::nst::DbusUnit), which the GPU clock frequencies need'
        elif not cpp.compiles(
            '''#include <nst/definitions.hpp>
            const tal::nst::Definition* probe = &tal::nst::pcie_port::unsupported_request_count;''',
            name: 'nvidia-tal catalog has the rows of revision 2026.12.22e',
            dependencies: nvidia_tal_nst,
        )
            nst_missing = 'the catalog of the installed nvidia-tal is older than revision 2026.12.22e: it lacks the PCIe port rows nsmd names (tal::nst::pcie_port::unsupported_request_count)'
        endif
    endif
    if nst_missing == '' and phosphor_dbus_interfaces.type_name() != 'internal'
        if not cpp.has_header(
            'com/nvidia/Telemetry/Nst/Device/server.hpp',
            dependencies: phosphor_dbus_interfaces,
        )
            nst_missing = 'the installed phosphor-dbus-interfaces has no com.nvidia.Telemetry.Nst.Device'
        elif not cpp.compiles(
            '''
            #include <com/nvidia/Telemetry/Nst/Device/server.hpp>
            using Dev = sdbusplus::com::nvidia::Telemetry::Nst::server::Device;
            auto probe(const Dev& d)
            {
                return d.sensorPeriods();
            }
            ''',
            name: 'phosphor-dbus-interfaces has Device.SensorPeriods',
            dependencies: phosphor_dbus_interfaces,
        )
            nst_missing = 'the installed phosphor-dbus-interfaces has no Device.SensorPeriods (com.nvidia.Telemetry.Nst.Device is older)'
        elif not cpp.has_header(
            'com/nvidia/Telemetry/Nst/Participant/server.hpp',
            dependencies: phosphor_dbus_interfaces,
        )
            nst_missing = 'the installed phosphor-dbus-interfaces has no com.nvidia.Telemetry.Nst.Participant'
        endif
    endif
    if nst_missing == ''
        nst_enabled = true
    elif nst_opt.enabled()
        error('-Dnst=enabled: ' + nst_missing)
    else
        message('NST streaming off: ' + nst_missing)
    endif
endif
if nst_enabled
    conf_data.set('ENABLE_NST', 0)
endif

if get_option('enable-histogram').enabled()
    # FEC histogram is supported on CX devices (CX9+, and CX8 per-platform), so it
    # must be available even on cx8-features builds. The heavier histograms stay
    # gated behind NVIDIA_HISTOGRAM (disabled under cx8-features to keep the image slim).
    conf_data.set('NVIDIA_FEC_HISTOGRAM', 1)
    if not cx8_features
        conf_data.set('NVIDIA_HISTOGRAM', 1)
    endif
endif

if get_option('enable-debug-token').enabled() and not cx8_features
    add_project_arguments('-DENABLE_DEBUG_TOKEN', language: ['cpp', 'c'])
endif
if get_option('enable-dot').enabled()
    add_project_arguments('-DENABLE_DOT', language: ['cpp', 'c'])
endif

if get_option('nvidia-manager-ready-csm').enabled()
    add_project_arguments(
        '-DNVIDIA_MANAGER_READY_CSM',
        language: ['cpp'],
    )
endif

if get_option('enable-debug-info').enabled() and not cx8_features
    add_project_arguments('-DENABLE_DEBUG_INFO', language: ['cpp', 'c'])
endif
conf_data.set10(
    'NETIR_DUMP_ENABLED',
    get_option('enable-netir-dump').enabled(),
)
conf_data.set10(
    'DIAGNOSTIC_DUMP_ENABLED',
    get_option('enable-diagnostic-dump').enabled(),
)

if get_option('enable-selective-wipe').enabled() and not cx8_features
    add_project_arguments('-DENABLE_SELECTIVE_WIPE', language: ['cpp', 'c'])
endif

if get_option('enable-network-adapter-reset').enabled() and not cx8_features
    add_project_arguments(
        '-DENABLE_NETWORK_ADAPTER_RESET',
        language: ['cpp', 'c'],
    )
endif

if get_option('enable-network-adapter-protection-option').enabled() or cx8_features
    add_project_arguments(
        '-DENABLE_NETWORK_ADAPTER_PROTECTION_OPTION',
        language: ['cpp', 'c'],
    )
endif

if get_option('enable-association-discovery').enabled()
    add_project_arguments(
        '-DENABLE_ASSOCIATION_DISCOVERY',
        language: ['cpp', 'c'],
    )
endif

if get_option('enable-event-gpu-uuid-label').enabled()
    add_project_arguments('-DENABLE_EVENT_GPU_UUID_LABEL', language: ['cpp'])
endif

if get_option('enable-pcie-aer-error').enabled() and not cx8_features
    add_project_arguments('-DENABLE_PCIE_AER_ERROR', language: ['cpp', 'c'])
endif

if get_option('enable-clock-output-state').enabled() and not cx8_features
    add_project_arguments('-DENABLE_CLOCK_OUTPUT_STATE', language: ['cpp', 'c'])
endif

if get_option('enable-pcie-ltssm-state').enabled() and not cx8_features
    add_project_arguments('-DENABLE_PCIE_LTSSM_STATE', language: ['cpp', 'c'])
endif

effective_sensors_all = get_option('nsm-sensors-all')
if cx8_features
    effective_sensors_all = false
endif

if (get_option('enable-error-injection').enabled() and not cx8_features) or get_option(
    'nsm-sensors-include',
).contains(
    'error-injection',
) or effective_sensors_all
    add_project_arguments('-DENABLE_ERROR_INJECTION', language: ['cpp', 'c'])
endif

if get_option('aer-error-status-priority')
    conf_data.set('AER_ERR_SENSOR_PRIORITY', 1)
else
    conf_data.set('AER_ERR_SENSOR_PRIORITY', 0)
endif

if get_option('per-lan-error-count-priority')
    conf_data.set('PER_LANE_ERROR_COUNT_PRIORITY', 1)
else
    conf_data.set('PER_LANE_ERROR_COUNT_PRIORITY', 0)
endif

if get_option('error-injection-priority')
    conf_data.set('ERROR_INJECTION_PRIORITY', 1)
else
    conf_data.set('ERROR_INJECTION_PRIORITY', 0)
endif

if get_option('confidential-compute-mode')
    conf_data.set('CONFIDENTIAL_COMPUTE_MODE_PRIORITY', 1)
endif

if get_option('confidential-compute-devtool-mode')
    conf_data.set('CONFIDENTIAL_COMPUTE_DEVTOOL_MODE_PRIORITY', 1)
endif

if get_option('accelerator-dbus').allowed()
    conf_data.set('ACCELERATOR_DBUS', 0)
endif

if get_option('tracing').enabled() and get_option('tests').enabled()
    error(
        'Cannot enable both features "tracing" and "tests" at a time. Please disable one of them.',
    )
endif

if get_option('tracing').enabled()
    summary('tracing', '-DLTTNG_TRACING', section: 'Enabled Tracing')
    conf_data.set('LTTNG_TRACING', 1)
    liblttng = dependency('lttng-ust', required: true)
    ldl = dependency('dl', required: true)
endif

conf_data.set('LOCAL_EID', get_option('local-eid'))

if get_option('enable-in-kernel-mctp').enabled()
    conf_data.set('MCTP_IN_KERNEL', 0)
endif

conf_data.set(
    'DELAY_BETWEEN_CONCURRENT_REQUESTS',
    get_option('delay-between-concurrent-requests'),
)

if get_option('fixup-missing-event-notification').enabled()
    conf_data.set('FIXUP_MISSING_EVENT_NOTIFICATION', 1)
endif

if get_option('nvidia-fpga-pcie-reference-clock-count').enabled()
    add_project_arguments(
        '-DNVIDIA_FPGA_PCIE_REFERENCE_CLOCK_COUNT',
        language: ['cpp', 'c'],
    )
endif

if get_option('mctp-eid-filtering')
    add_project_arguments('-DFILTER_MCTP_EID=true', language: ['cpp', 'c'])
else
    add_project_arguments('-DFILTER_MCTP_EID=false', language: ['cpp', 'c'])
endif

nsm_port_all = get_option('nsm-port-all')
nsm_port_include = get_option('nsm-port-include')
if cx8_features
    nsm_port_all = false
endif
if nsm_port_all or nsm_port_include.contains('lldp')
    add_project_arguments('-DENABLE_LLDP', language: ['cpp'])
endif

conf_data.set('MCTP_EID_TO_FILTER', get_option('mctp-eid-to-filter'))
conf_data.set(
    'MCTP_SOCKET_RECEIVE_BUFFER_SIZE',
    get_option('mctp-socket-receive-buffer-size'),
)

configure_file(output: 'config.h', configuration: conf_data)

add_project_arguments(
    '-include',
    join_paths(meson.current_build_dir(), 'config.h'),
    language: ['c', 'cpp'],
)

#
# Retry backoff configuration (single, unambiguous array option: [maxRetries, delayMs])
#
retry_backoff = get_option('retry-backoff')
if retry_backoff.length() != 2
    error('retry-backoff must have exactly two items: [maxRetries, delayMs]')
endif

max_retries = retry_backoff[0].to_int()
delay_ms = retry_backoff[1].to_int()

if max_retries < 0 or max_retries > 255
    error('retry-backoff: maxRetries must be 0..255')
endif
if delay_ms < 1 or delay_ms > 4294967295
    error('retry-backoff: delayMs must be 1..4294967295')
endif

retry_conf = configuration_data()
retry_conf.set('RETRY_BACKOFF_MAX_RETRIES', max_retries)
retry_conf.set('RETRY_BACKOFF_DELAY_MS', delay_ms)

configure_file(output: 'retry_backoff_config.h', configuration: retry_conf)

add_project_arguments(
    '-include',
    join_paths(meson.current_build_dir(), 'retry_backoff_config.h'),
    language: ['c', 'cpp'],
)

openssl_dep = dependency('openssl', required: true)

dynamic_linker = []

deps = [
    CLI11_dep,
    nlohmann_json,
    sdbusplus,
    sdeventplus,
    phosphor_dbus_interfaces,
    phosphor_logging,
    openssl_dep,
]

if get_option('shmem').enabled() and not cx8_features
    nvidia_shmem = dependency('nvidia-tal', required: true)
    deps += nvidia_shmem
endif

if nst_enabled
    # NST streaming is a nvidia-tal module: nsmd only puts the catalog
    # definition and the device identity on the records it already feeds
    # (producer contract v3); libnst is the module's dependency, not nsmd's.
    # nvidia_tal_nst was resolved with the option above.
    if not (get_option('shmem').enabled() and not cx8_features)
        deps += nvidia_tal_nst
    endif
endif

if (get_option('shmem').enabled() and not cx8_features) or nst_enabled
    # Coordinated rebuild (contract v3 F): sharedMemCommon.cpp fills the
    # trailing record fields (definition, identity, periodMs) whenever
    # nvidia-tal is a dependency (NST on or off), so they must exist in the
    # installed nvidia-tal, or the image mixes record layouts. periodMs is
    # the newest of the three, so it is the one probed. A subproject nvidia-tal (local builds) is built
    # from source alongside and cannot be probed this way; it is current by
    # construction.
    nvidia_tal_probe = dependency('nvidia-tal', required: true)
    if nvidia_tal_probe.type_name() != 'internal' and not cpp.has_member(
        'tal::TelemetryData',
        'periodMs',
        prefix: '#include <tal.hpp>',
        dependencies: nvidia_tal_probe,
    )
        error(
            'nsmd needs a nvidia-tal whose record carries the period (tal::TelemetryData::periodMs); the installed tal.hpp is older',
        )
    endif
endif

systemd = dependency('systemd')
systemd_system_unit_dir = systemd.get_variable(pkgconfig: 'systemdsystemunitdir')

# Build libnsm static library first (used by nsmtool, mockupResponder)
subdir('libnsm')

subdir('services')
subdir('nsmtool')
subdir('nsmd')

if get_option('mockup-responder').enabled()
    subdir('mockupResponder')
endif

if get_option('tests').enabled()
    subdir('common/test')
    subdir('debug-token/test')
    subdir('libnsm/test')
    subdir('mockupResponder/test')
    subdir('nsmtool/test')
    subdir('dot/test')
endif
