compile_args = [
    '-Wconversion', '-Wno-sign-conversion', '-Wno-implicit-int-conversion',
    '-Wdouble-promotion',
    '-Wredundant-parens',
    '-Wstrict-prototypes',
    '-Wundef',
    '-Wunused',
]
linking_args = [
    '-static-libgcc',
    '-static-libstdc++',
]
dependencies = []

add_global_arguments(
    '-Wno-unused',
)
add_global_link_arguments(
    '-fdiagnostics-absolute-paths',  # Paths can be ctrl-clicked without being in build directory
)

# c7zip (basic C wrapper for 7-Zip)
c7zip_proj = subproject('c7zip')
c7zip = c7zip_proj.get_variable('c7zip_dep')
dependencies += [c7zip]

# cwalk
cwalk_proj = subproject('cwalk')
cwalk = cwalk_proj.get_variable('cwalk_dep')
dependencies += [cwalk]
