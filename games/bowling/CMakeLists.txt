# bowling: ten frames on a real alley, ported from the original Lua game.
#   bowling                    the game
#   bowling_auto               plays itself through the controls (pad and touch in turn), for cart-smoke
#   bowling_rules_check        the scoring against tests/bowling-rules.mjs's own scorer (native only)
#   bowling_rules_check_broken its control: a strike's bonus forgets its second ball (must fail)
#   bowling_simcheck           the pin action, the hook and the pinsetter without a window (native only)
#   bowling_simcheck_nopins    its control: pins pass through each other (must fail the pin-action rule)
set(BW_SIM src/rules.c src/shot.c src/sim.c)
if(NOT CW_CART)
  add_executable(bowling_rules_check tools/rules_check.c src/rules.c)
  add_executable(bowling_rules_check_broken tools/rules_check.c src/rules.c)
  target_compile_definitions(bowling_rules_check_broken PRIVATE BOWLING_RULES_BROKEN=1)
  add_executable(bowling_simcheck tools/simcheck.c ${BW_SIM})
  target_link_libraries(bowling_simcheck PRIVATE cartwheel m)
  add_executable(bowling_simcheck_nopins tools/simcheck.c ${BW_SIM})
  target_link_libraries(bowling_simcheck_nopins PRIVATE cartwheel m)
  target_compile_definitions(bowling_simcheck_nopins PRIVATE BOWLING_NO_PIN_ACTION=1)
endif()
