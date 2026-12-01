# fivecardstud: heads-up five card stud against the dealer, in a 3D card room. One source with sevencardstud and fivecardstud
# (games/common/stud: the rules in stud.c, the app in stud_app.c), ST_N = 5.
#   fivecardstud        the game
#   fivecardstud_auto   plays itself through the controls (pad presses, taps and clicks in turn): cart-smoke, the gates
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/fivecardstud.txt)
set(ST_SRC ${CARDKIT_DIR}/../stud/stud_app.c ${CARDKIT_DIR}/../stud/stud.c)
ck_add_app(fivecardstud SOURCES ${ST_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
ck_add_app(fivecardstud_auto SOURCES ${ST_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(fivecardstud PRIVATE ST_N=5)
target_compile_definitions(fivecardstud_auto PRIVATE ST_N=5 ST_AUTOPILOT=1)
add_dependencies(fivecardstud_auto_pack fivecardstud_pack)
