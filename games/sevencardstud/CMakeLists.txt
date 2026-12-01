# sevencardstud: heads-up seven card stud against the dealer, in a 3D card room. One source with sevencardstud and fivecardstud
# (games/common/stud: the rules in stud.c, the app in stud_app.c), ST_N = 7.
#   sevencardstud        the game
#   sevencardstud_auto   plays itself through the controls (pad presses, taps and clicks in turn): cart-smoke, the gates
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/sevencardstud.txt)
set(ST_SRC ${CARDKIT_DIR}/../stud/stud_app.c ${CARDKIT_DIR}/../stud/stud.c)
ck_add_app(sevencardstud SOURCES ${ST_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
ck_add_app(sevencardstud_auto SOURCES ${ST_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(sevencardstud PRIVATE ST_N=7)
target_compile_definitions(sevencardstud_auto PRIVATE ST_N=7 ST_AUTOPILOT=1)
add_dependencies(sevencardstud_auto_pack sevencardstud_pack)
