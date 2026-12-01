# tricktable: the card room and the four-seat trick table the trick-taking games share (spades, pinochle):
# the room, the cards in 3D, the HUD, the family input, the sounds and the self-playing seat.
# A game adds ${TRICKTABLE_SOURCES} to its bk_add_app and the directory to its include path.
set(TRICKTABLE_DIR ${CMAKE_CURRENT_LIST_DIR})
set(TRICKTABLE_SOURCES
  ${TRICKTABLE_DIR}/tt_geo.c
  ${TRICKTABLE_DIR}/tt_tex.c
  ${TRICKTABLE_DIR}/tt_room.c
  ${TRICKTABLE_DIR}/tt_faces.c
  ${TRICKTABLE_DIR}/tt_table.c
  ${TRICKTABLE_DIR}/tt_hud.c
  ${TRICKTABLE_DIR}/tt_input.c
  ${TRICKTABLE_DIR}/tt_sound.c)
