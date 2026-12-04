set(COMPONENT_SRCDIRS "src sdl12 port sdlpal sdlpal/adplug sdlpal/timidity")
set(COMPONENT_ADD_INCLUDEDIRS "include sdl12 port sdlpal sdlpal/sdl_compat sdlpal/timidity sdlpal/adplug .")
set(COMPONENT_REQUIRES "retro-go")
register_component()

rg_setup_compile_options(
    -Os
    -Wno-error=char-subscripts
    -Wno-error=maybe-uninitialized
    -Wno-error=array-bounds
    -Wno-error=format
    -Wno-error=format-overflow=
    -Wno-error=format-truncation=
    -Wno-error=stringop-truncation
    -Wno-error=stringop-overflow=
    -Wno-error=pointer-sign
    -Wno-error=int-conversion
    -Wno-error=implicit-function-declaration
    -Wno-error=misleading-indentation
    -Wno-error=tautological-compare
    -Wno-error=unused-variable
    -Wno-error=unused-but-set-variable
    -Wno-error=unused-function
    -Wno-error=sign-compare
    -Wno-error=deprecated-declarations
    -Wno-error=incompatible-pointer-types
    -Wno-error=enum-conversion
    -Wno-error=parentheses
    -Wno-error=unused-label
    -Wno-error=uninitialized
    -Wno-error=switch
    -Wno-error=return-type
    -Wno-error=dangling-else
    -Wno-error=unused-but-set-parameter
    -Wno-error=missing-braces
    -Wno-error=dangling-pointer=
    -Wno-dangling-pointer
    -Wno-error=sequence-point
    -Wno-sequence-point
    -Wno-error
    -DLOG_LOCAL_LEVEL=ESP_LOG_WARN
    -fstack-usage
)
