# cardkit: what the poker games share (docs/cardkit.md): the deck and its shuffle, the family's input edges and
# tweens, poker hands (CARDKIT_RULES_SOURCES, pure C: the rules checks link them alone), and the card room in 3D
# (cards with painted faces, the table, the chips, the lamp; the HUD's type and buttons; the sounds).
#
#   ck_add_app(<name> SOURCES ... [any cw_add_app argument])
#
# is bk_add_app (cw_add_app with the table-game kit, whose bk_card the cards are) plus the kit's sources and the one
# shared card face painter (tricktable/tt_faces.c): a game includes "cardkit/ck_card.h" and so on. The assets
# the kit reads (the font, the dealer, the sounds; the faces from games/common/tricktable/assets/cards) are packed by
# each game's roots.txt from
# games/common/cardkit/assets.
set(CARDKIT_DIR ${CMAKE_CURRENT_LIST_DIR})
set(CARDKIT_RULES_SOURCES
  ${CARDKIT_DIR}/ck_cards.c
  ${CARDKIT_DIR}/ck_input.c
  ${CARDKIT_DIR}/ck_poker.c)
set(CARDKIT_VIEW_SOURCES
  ${CARDKIT_DIR}/ck_card.c
  ${CARDKIT_DIR}/ck_faces.c
  ${CARDKIT_DIR}/ck_tex.c
  ${CARDKIT_DIR}/ck_room.c
  ${CARDKIT_DIR}/ck_chips.c
  ${CARDKIT_DIR}/ck_hud.c
  ${CARDKIT_DIR}/ck_sound.c
  ${CARDKIT_DIR}/ck_app.c
  ${CARDKIT_DIR}/ck_ground.c)

function(ck_add_app name)
  bk_add_app(${name} ${ARGN})
  target_sources(${name} PRIVATE ${CARDKIT_RULES_SOURCES} ${CARDKIT_VIEW_SOURCES} ${CARDKIT_DIR}/../tricktable/tt_faces.c)
endfunction()
