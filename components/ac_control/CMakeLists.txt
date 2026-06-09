idf_component_register(
    SRCS "ac_state.c" "ac_controller.c"
    INCLUDE_DIRS "include"
    REQUIRES daikin_ir freertos
)
