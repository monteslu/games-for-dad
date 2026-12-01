/* cardkit: the font (ck_faces.h). */
#include "ck_faces.h"

#include "cartwheel/core.h"

static cw_font FONT;

void ck_faces_init(void) {
  if (FONT.id) return;
  FONT = cw_font_load("fonts/AtkinsonHyperlegible-Bold.ttf", &(cw_font_desc){ .bake_size = 96, .sdf_padding = 12 });
  if (!FONT.id) CW_FATAL("cardkit: fonts/AtkinsonHyperlegible-Bold.ttf did not load (is the cardkit asset dir staged?)");
}

cw_font ck_font(void) {
  ck_faces_init();
  return FONT;
}
