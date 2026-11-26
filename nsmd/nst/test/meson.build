# The one NST rule nsmd owns (producer contract v3): which catalog
# row an nsmd numeric sensor is. Registration, identity, held knobs and rebind
# are tested in nvidia-tal (lib/nst/test).
test(
    'nstDefinitions_test',
    executable(
        'nstDefinitions_test',
        'nstDefinitions_test.cpp',
        implicit_include_directories: false,
        include_directories: ['.', '..'],
        link_args: dynamic_linker,
        dependencies: tests_deps,
    ),
    workdir: meson.current_source_dir(),
)

# The NST read-out publisher: read-outs fed on a mocked bus; the
# object appears at /xyz/openbmc_project/telemetry/nst/devices/<URN> with
# the six properties, an update is one PropertiesChanged, removal deletes
# it, a change posted after the publisher is gone is dropped.
# The NST participant publisher (Participant interface, 19 Nov 2026): the
# one object at /xyz/openbmc_project/telemetry/nst/participant, Role
# Producer, Name and Role constant; an applied read-out is one
# PropertiesChanged naming what moved (State, Reason, Connected),
# an unchanged one is silent; a change after the publisher is gone is dropped.
test(
    'nstParticipant_test',
    executable(
        'nstParticipant_test',
        'nstParticipant_test.cpp',
        implicit_include_directories: false,
        include_directories: ['.', '..'],
        link_args: dynamic_linker,
        dependencies: tests_deps,
    ),
    workdir: meson.current_source_dir(),
)

test(
    'nstReadout_test',
    executable(
        'nstReadout_test',
        'nstReadout_test.cpp',
        implicit_include_directories: false,
        include_directories: ['.', '..'],
        link_args: dynamic_linker,
        dependencies: tests_deps,
    ),
    workdir: meson.current_source_dir(),
)

# The knob bridge: status mapping, value check and rounding, the setter
# call with its persistency, the outcome reported once (success, device
# unreachable, timeout, throwing setter), the loop-post hook.
test(
    'nstKnobBridge_test',
    executable(
        'nstKnobBridge_test',
        'nstKnobBridge_test.cpp',
        implicit_include_directories: false,
        include_directories: ['.', '..'],
        link_args: dynamic_linker,
        dependencies: tests_deps,
    ),
    workdir: meson.current_source_dir(),
)
