// TrueType/CFF font import: base/sources/iron_ttf.c, driven the way iron_draw.c loads a font.
#include "fuzz_util.h"
#define IRON_TTF_HEADER_ONLY
#include "iron_ttf.c" // header half only: the API types and prototypes

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// iron_ttf_* take no length: the app hands them the whole font file. The heap copy bounds
	// every read to exactly the input.
	// iron_ttf_get_font_offset reads the 12-byte sfnt/ttc header unconditionally (iron_ttf.c
	// ttf_is_font/ttf_is_ttc), so at least a header is the API's precondition.
	if (size < 12)
		return -1;
	uint8_t *font   = fuzz_copy(data, size);
	int      offset = iron_ttf_get_font_offset(font, 0);
	iron_ttf_t info;
	if (offset < 0 || !iron_ttf_init(&info, font, offset)) {
		free(font);
		return 0;
	}
	float scale = iron_ttf_scale_for_pixel_height(&info, 16.0f);
	int   ascent, descent, gap;
	iron_ttf_get_vmetrics(&info, &ascent, &descent, &gap);
	static const int cps[] = {'A', 'g', '0', ' ', '?', 0xe9, 0x4e2d, 0x1f600};
	int              prev  = 0;
	for (unsigned i = 0; i < sizeof(cps) / sizeof(cps[0]); i++) {
		int g = iron_ttf_find_glyph(&info, cps[i]);
		int adv, lsb, x0, y0, x1, y1;
		iron_ttf_get_hmetrics(&info, g, &adv, &lsb);
		if (prev)
			iron_ttf_get_kern_advance(&info, prev, g);
		prev = g;
		if (!iron_ttf_get_glyph_box(&info, g, &x0, &y0, &x1, &y1))
			continue;
		iron_ttf_vertex_t *verts = NULL;
		int                n     = iron_ttf_get_glyph_shape(&info, g, &verts);
		if (n > 0 && verts) {
			uint8_t           pixels[32 * 32];
			iron_ttf_bitmap_t bm = {.w = 32, .h = 32, .stride = 32, .pixels = pixels};
			iron_ttf_rasterize(&bm, 0.35f, verts, n, scale, scale, 0, 0, 0, 0, 1);
		}
		iron_ttf_free_shape(verts);
	}
	free(font);
	return 0;
}
