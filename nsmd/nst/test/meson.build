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
