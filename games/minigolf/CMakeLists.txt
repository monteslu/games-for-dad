# minigolf: 22 holes of putting on a garden course, no clock and no way to lose.
#   minigolf        the game
#   minigolf_auto   plays itself through the controls (pad and touch drags in turn), for cart-smoke
set(MG_SIM src/sim.c src/holes_data.c)
set(MG_SRC src/main.c src/course.c src/plants.c src/geom.c src/textures.c src/fx.c src/sky.c src/sound.c ${MG_SIM})
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/minigolf.txt)
cw_add_app(minigolf SOURCES ${MG_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
cw_add_app(minigolf_auto SOURCES ${MG_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(minigolf_auto PRIVATE MINIGOLF_AUTOPILOT=1)
add_dependencies(minigolf_auto_pack minigolf_pack)
