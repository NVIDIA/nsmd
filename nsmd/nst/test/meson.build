# The one NST rule nsmd owns (producer contract v3): which catalogue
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
