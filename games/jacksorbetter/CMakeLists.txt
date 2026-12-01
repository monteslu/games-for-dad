# jacksorbetter: video poker (full-pay 9/6 Jacks or Better) at a card table in a 3D card room.
#   jacksorbetter        the game
#   jacksorbetter_auto   plays itself through the controls (pad presses, taps and clicks in turn): cart-smoke, the gates
#   poker_rules_check    the three poker games' rules against traces of the original Lua carts (tests/poker-rules.mjs;
#                        native only; built here because Jacks or Better is the first of the three)
set(CW_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/jacksorbetter.txt)
set(JB_SRC src/main.c src/rules.c)
ck_add_app(jacksorbetter SOURCES ${JB_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
ck_add_app(jacksorbetter_auto SOURCES ${JB_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt)
target_compile_definitions(jacksorbetter_auto PRIVATE JB_AUTOPILOT=1)
add_dependencies(jacksorbetter_auto_pack jacksorbetter_pack)
if(NOT CW_CART)
  add_executable(poker_rules_check ${CARDKIT_DIR}/../stud/poker_rules_check.c ${CARDKIT_DIR}/../stud/stud.c src/rules.c
    ${CARDKIT_RULES_SOURCES})
  target_include_directories(poker_rules_check PRIVATE ${CARDKIT_DIR}/..)
  target_compile_definitions(poker_rules_check PRIVATE CK_POKER_BREAK=1 ST_STUD_BREAK=1 CK_INPUT_BREAK=1)
  target_link_libraries(poker_rules_check PRIVATE m)
endif()
