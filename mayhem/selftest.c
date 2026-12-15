// Known-answer self-test for the parsers the fuzz targets cover. Each check decodes a fixed
// input (inline, or a file committed upstream) and asserts the decoded values.
// Prints one "PASS <name>" / "FAIL <name>" line per check; mayhem/test.sh counts them.
#include "fuzz_util.h"
#include "iron_armpack.h"
#include "iron_image.h"
#include "iron_json.h"
#include "iron_lz4.h"
#include "iron_map.h"
#include "iron_obj.h"
#include "iron_zip.h"
#include <math.h>
#include <stdio.h>
#define IRON_TTF_HEADER_ONLY
#include "iron_ttf.c"
#define IRON_OGG_HEADER_ONLY
#include "iron_ogg.c"

void *io_svg_parse(char *buf);
void *io_gltf_parse(char *buf, size_t size, const char *path);
void *io_fbx_parse(char *buf, size_t size);
void *io_psd_parse(uint8_t *buf, size_t buf_size, const char *file_name);
void *io_exr_parse(uint8_t *buf, size_t buf_size);
void *io_tiff_parse(uint8_t *buf, size_t buf_size);

// mayhem/harnesses/stubs.c hands every decoded image (the GPU upload) and PSD layer to these hooks.
extern void (*stub_texture_hook)(const uint8_t *px, size_t len, int width, int height, int format);
extern void (*stub_layer_hook)(const char *layer_name);

// The last decoded image: size, format, FNV-1a of its pixel bytes and a copy of the pixels.
static struct {
	int      count, w, h, format;
	size_t   len;
	uint32_t fnv, first_fnv;
	uint8_t *px;
} tex;
static char layers[256];

static void on_texture(const uint8_t *px, size_t len, int w, int h, int format) {
	tex.count++;
	tex.w = w, tex.h = h, tex.format = format, tex.len = len;
	tex.fnv = 2166136261u;
	for (size_t i = 0; i < len; i++)
		tex.fnv = (tex.fnv ^ px[i]) * 16777619u;
	if (tex.count == 1)
		tex.first_fnv = tex.fnv;
	free(tex.px);
	tex.px = malloc(len ? len : 1);
	memcpy(tex.px, px, len);
}

static void on_layer(const char *name) {
	if (strlen(layers) + strlen(name) + 2 < sizeof(layers)) {
		strcat(layers, name);
		strcat(layers, "|");
	}
}

static int failed = 0;
static void check(const char *name, bool ok) {
	printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok)
		failed++;
}

static uint8_t *read_file(const char *path, size_t *len) {
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *p = malloc(n + 1);
	*len       = fread(p, 1, n, f);
	p[*len]    = 0;
	fclose(f);
	return p;
}

int main(int argc, char **argv) {
	const char *src = argc > 1 ? argv[1] : ".";
	char        path[4096];

	// JSON -> map
	{
		// json_parse_to_map stores scalars as their source text, nested keys as "a.b"
		char        js[] = "{\"width\": 640, \"ui\": {\"scale\": 2.5}, \"name\": \"a\\nb\"}";
		any_map_t  *m    = json_parse_to_map(js);
		const char *w    = m ? any_map_get(m, "width") : NULL;
		const char *s    = m ? any_map_get(m, "ui.scale") : NULL;
		const char *n    = m ? any_map_get(m, "name") : NULL;
		check("json_map_number", w && strcmp(w, "640") == 0 && s && strcmp(s, "2.5") == 0);
		check("json_map_string", n && strcmp(n, "a\nb") == 0);
	}
	// JSON -> armpack -> JSON
	{
		char      js[] = "{\"a\":7,\"s\":\"hi\"}";
		buffer_t *ap   = json_encode_to_armpack(js);
		char     *back = ap ? armpack_decode_to_json(ap) : NULL;
		check("json_armpack_roundtrip", back && strstr(back, "\"a\"") && strstr(back, "7") && strstr(back, "\"hi\""));
	}
	// LZ4 round trip
	{
		const char *msg = "armorpaint armorpaint armorpaint layer pixels layer pixels 0123456789";
		uint32_t    n   = (uint32_t)strlen(msg);
		buffer_t    in  = {.buffer = (uint8_t *)msg, .length = n, .capacity = n};
		buffer_t   *enc = lz4_encode(&in);
		buffer_t   *dec = enc ? lz4_decode(enc, n) : NULL;
		check("lz4_roundtrip", dec && dec->length == n && memcmp(dec->buffer, msg, n) == 0);
	}
	// Deflate/inflate round trip, zlib and raw
	for (int raw = 0; raw < 2; raw++) {
		char     msg[512];
		for (int i = 0; i < 512; i++)
			msg[i] = "inflate-me "[i % 11];
		buffer_t  in  = {.buffer = (uint8_t *)msg, .length = 512, .capacity = 512};
		buffer_t *enc = iron_deflate(&in, raw);
		buffer_t *dec = enc ? iron_inflate(enc, raw) : NULL;
		check(raw ? "inflate_raw_roundtrip" : "inflate_zlib_roundtrip", dec && dec->length == 512 && memcmp(dec->buffer, msg, 512) == 0);
	}
	// OBJ: one quad (two triangles after triangulation)
	{
		char     obj[] = "o quad\nv 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\nf 1/1 2/2 3/3 4/4\n";
		buffer_t b     = {.buffer = (uint8_t *)obj, .length = strlen(obj), .capacity = strlen(obj)};
		raw_mesh_t *r  = obj_parse(&b, 'o', 0, false);
		check("obj_quad", r && r->inda && r->inda->length == 6 && r->posa && r->posa->length == 16 && !r->has_next);
	}
	// PNG texture committed upstream: 256x256
	{
		size_t   n;
		snprintf(path, sizeof(path), "%s/base/assets/bnoise256.png", src);
		uint8_t *png = read_file(path, &n);
		int      w = 0, h = 0, c = 0;
		uint8_t *px = png ? iron_image_load(png, (int)n, &w, &h, &c) : NULL;
		check("png_decode", px && w == 256 && h == 256 && c > 0);
	}
	// Font committed upstream
	{
		size_t   n;
		snprintf(path, sizeof(path), "%s/base/assets/font.ttf", src);
		uint8_t   *ttf = read_file(path, &n);
		iron_ttf_t info;
		bool       ok = ttf && iron_ttf_init(&info, ttf, iron_ttf_get_font_offset(ttf, 0));
		int        g  = ok ? iron_ttf_find_glyph(&info, 'A') : 0;
		int        adv = 0, lsb = 0;
		if (g)
			iron_ttf_get_hmetrics(&info, g, &adv, &lsb);
		iron_ttf_vertex_t *v  = NULL;
		int                nv = g ? iron_ttf_get_glyph_shape(&info, g, &v) : 0;
		check("ttf_glyph_A", ok && g > 0 && adv > 0 && nv > 3);
	}
	// glTF: one triangle with an embedded base64 buffer
	{
		// 3 float3 positions (36 bytes) + 3 u16 indices (6 bytes, padded to 8)
		char gltf[] =
		    "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0,\"name\":\"tri\"}],"
		    "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":1}]}],"
		    "\"buffers\":[{\"byteLength\":44,\"uri\":\"data:application/octet-stream;base64,"
		    "AAAAAAAAAAAAAAAAAACAPwAAAAAAAAAAAAAAAAAAgD8AAAAAAAABAAIAAAA=\"}],"
		    "\"bufferViews\":[{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36},{\"buffer\":0,\"byteOffset\":36,\"byteLength\":6}],"
		    "\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"min\":[0,0,0],\"max\":[1,1,0]},"
		    "{\"bufferView\":1,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}]}";
		raw_mesh_t *r = io_gltf_parse(gltf, strlen(gltf), "tri.gltf");
		check("gltf_triangle", r && r->inda && r->inda->length == 3 && r->name && strcmp(r->name, "tri") == 0 && !r->has_next);
	}

	stub_texture_hook = on_texture;
	stub_layer_hook   = on_layer;

	// The image decoders below run on seed files committed in mayhem/<target>/testsuite. Each
	// expected FNV-1a was checked against an independent decoder: Pillow for TIFF and PSD, the
	// OpenEXR library for EXR (bit-exact, as RGBA with A = 1 where the file has none).
	// TIFF: LZW big-endian RGB, LZW + horizontal predictor RGBA, Adobe deflate + predictor, 16-bit
	// gray LZW, PackBits gray, 8-bit palette, 2x2 raw RGB.
	{
		static const struct {
			const char *file;
			int         w, h;
			uint32_t    fnv;
		} tifs[] = {
		    {"rgb_be_lzw.tif", 12, 6, 0xf4ce0a09},          {"rgba_lzw_pred.tif", 16, 8, 0xbcf0ea65},
		    {"rgb_deflate32946_pred.tif", 16, 8, 0x25c8d705}, {"gray16_be_lzw.tif", 8, 8, 0x1ff3d7b5},
		    {"gray_packbits.tif", 16, 8, 0x99dbbb65},         {"palette8.tif", 8, 4, 0x358ac5b5},
		    {"tiny_rgb.tif", 2, 2, 0xa3f66bad},
		};
		for (size_t i = 0; i < sizeof(tifs) / sizeof(tifs[0]); i++) {
			size_t n;
			snprintf(path, sizeof(path), "%s/mayhem/tiff/testsuite/%s", src, tifs[i].file);
			uint8_t *b = read_file(path, &n);
			tex.count  = 0;
			void *r    = b ? io_tiff_parse(b, n) : NULL;
			char  name[96];
			snprintf(name, sizeof(name), "tiff_%s", tifs[i].file);
			check(name, r && tex.count == 1 && tex.w == tifs[i].w && tex.h == tifs[i].h && tex.fnv == tifs[i].fnv);
			free(b);
		}
	}
	// PSD: flat raw and RLE composites (2x2), and a layered file whose composite, layer and mask
	// names are asserted.
	{
		static const struct {
			const char *file;
			int         w, h;
			uint32_t    fnv;
		} psds[] = {{"tiny_raw.psd", 2, 2, 0xa2b6f896}, {"tiny_rle.psd", 2, 2, 0x01a89665}};
		for (size_t i = 0; i < 2; i++) {
			size_t n;
			snprintf(path, sizeof(path), "%s/mayhem/psd/testsuite/%s", src, psds[i].file);
			uint8_t *b = read_file(path, &n);
			tex.count  = 0;
			void *r    = b ? io_psd_parse(b, n, psds[i].file) : NULL;
			char  name[96];
			snprintf(name, sizeof(name), "psd_%s", psds[i].file);
			check(name, r && tex.count == 1 && tex.w == psds[i].w && tex.h == psds[i].h && tex.fnv == psds[i].fnv);
			free(b);
		}
		// The tiny_raw pixels themselves: red, green / blue, yellow, all opaque.
		size_t n;
		snprintf(path, sizeof(path), "%s/mayhem/psd/testsuite/tiny_raw.psd", src);
		uint8_t *b = read_file(path, &n);
		tex.count  = 0;
		void *r    = b ? io_psd_parse(b, n, "tiny_raw.psd") : NULL;
		static const uint8_t rgby[16] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 0, 255};
		check("psd_tiny_raw_pixels", r && tex.count == 1 && tex.len == 16 && memcmp(tex.px, rgby, 16) == 0);
		free(b);
		// Layered 8-bit file: the composite (first upload, 12x12), then one layer and its mask.
		snprintf(path, sizeof(path), "%s/mayhem/psd/testsuite/layers8_raw_mask_black.psd", src);
		b         = read_file(path, &n);
		tex.count = 0;
		layers[0] = 0;
		r         = b ? io_psd_parse(b, n, "layers.psd") : NULL;
		check("psd_layers", r && tex.count == 3 && tex.first_fnv == 0xcaf30d5d && tex.w == 12 && tex.h == 12 &&
		                        strcmp(layers, "Offset layer|Offset layer_mask|") == 0);
		free(b);
	}
	// EXR: one 16x40 RGB half image stored as none, RLE, ZIPS, ZIP and PIZ (all decode to the same
	// half RGBA pixels), float PIZ, RGBA half PIZ / float ZIP, and luminance-only files.
	{
		static const struct {
			const char *file;
			int         w, h, format;
			uint32_t    fnv;
		} exrs[] = {
		    {"rgb_half_none.exr", 16, 40, 1, 0xe5510dad},  {"rgb_half_rle.exr", 16, 40, 1, 0xe5510dad},
		    {"rgb_half_zips.exr", 16, 40, 1, 0xe5510dad},  {"rgb_half_zip.exr", 16, 40, 1, 0xe5510dad},
		    {"rgb_half_piz.exr", 16, 40, 1, 0xe5510dad},   {"rgb_float_piz.exr", 8, 40, 2, 0xcb115385},
		    {"rgb_float_none.exr", 8, 6, 2, 0x47e03378},   {"rgba_half_piz.exr", 12, 70, 1, 0x1cd93131},
		    {"rgba_float_zip.exr", 8, 34, 2, 0x39087922},  {"y_half_zips.exr", 64, 6, 1, 0x0de7ad87},
		    {"y_float_rle.exr", 16, 12, 2, 0x48a3b9b5},
		};
		for (size_t i = 0; i < sizeof(exrs) / sizeof(exrs[0]); i++) {
			size_t n;
			snprintf(path, sizeof(path), "%s/mayhem/exr/testsuite/%s", src, exrs[i].file);
			uint8_t *b = read_file(path, &n);
			tex.count  = 0;
			void *r    = b ? io_exr_parse(b, n) : NULL;
			char  name[96];
			snprintf(name, sizeof(name), "exr_%s", exrs[i].file);
			check(name, r && tex.count == 1 && tex.w == exrs[i].w && tex.h == exrs[i].h && tex.format == exrs[i].format &&
			                tex.fnv == exrs[i].fnv);
			free(b);
		}
		// rgb_float_none.exr's first pixel is (0, 0.125, 0.25) with A = 1.
		size_t n;
		snprintf(path, sizeof(path), "%s/mayhem/exr/testsuite/rgb_float_none.exr", src);
		uint8_t *b = read_file(path, &n);
		tex.count  = 0;
		void *r    = b ? io_exr_parse(b, n) : NULL;
		float px[4] = {-1, -1, -1, -1};
		if (r && tex.len >= 16)
			memcpy(px, tex.px, 16);
		check("exr_float_pixel", px[0] == 0.0f && px[1] == 0.125f && px[2] == 0.25f && px[3] == 1.0f);
		free(b);
	}
	// SVG: shapes.svg is 16x16 under translate(1,1) scale(0.9): pixel (4,4) is inside the red rect,
	// (8,8) inside the blue circle, (11,10) inside the rgb(0,128,0) path drawn over the circle, and
	// the top-right corner is empty.
	{
		size_t n;
		snprintf(path, sizeof(path), "%s/mayhem/svg/testsuite/shapes.svg", src);
		char *svg = (char *)read_file(path, &n);
		tex.count = 0;
		void *r   = svg ? io_svg_parse(svg) : NULL;
		bool  ok  = r && tex.count == 1 && tex.w == 16 && tex.h == 16 && tex.format == 0 && tex.len == 16 * 16 * 4;
		if (ok) {
			const uint8_t *red = tex.px + (4 * 16 + 4) * 4, *blue = tex.px + (8 * 16 + 8) * 4, *green = tex.px + (10 * 16 + 11) * 4;
			const uint8_t *corner = tex.px + (0 * 16 + 15) * 4;
			ok = memcmp(red, "\xff\x00\x00\xff", 4) == 0 && memcmp(blue, "\x00\x00\xff\xff", 4) == 0 &&
			     memcmp(green, "\x00\x80\x00\xff", 4) == 0 && corner[3] == 0;
		}
		check("svg_shapes", ok);
		free(svg);
	}
	// FBX ASCII: one triangle (0,0,0) (1,0,0) (0,1,0) moved by Lcl Translation (1,2,3). Positions are
	// stored as int16 of (x, -z, y) / scale_pos, with scale_pos = 3, the largest coordinate.
	{
		size_t n;
		snprintf(path, sizeof(path), "%s/mayhem/fbx/testsuite/tri_ascii.fbx", src);
		char       *fbx = (char *)read_file(path, &n);
		raw_mesh_t *r   = fbx ? io_fbx_parse(fbx, n) : NULL;
		static const int16_t pos[12] = {10922, -32767, 21844, 0, 21844, -32767, 21844, 0, 10922, -32767, 32767, 0};
		bool ok = r && r->name && strcmp(r->name, "tri") == 0 && !r->has_next && r->scale_pos == 3.0f && r->posa && r->posa->length == 12 &&
		          memcmp(r->posa->buffer, pos, sizeof(pos)) == 0 && r->inda && r->inda->length == 3 && r->inda->buffer[0] == 0 &&
		          r->inda->buffer[1] == 1 && r->inda->buffer[2] == 2 && r->nora && r->nora->length == 6 && r->texa && r->texa->length == 6;
		check("fbx_triangle", ok);
	}
	// Ogg Vorbis (seeds encoded by libvorbis through libsndfile): a 0.25 s 440 Hz sine at amplitude
	// 0.5, mono 8 kHz, and a 0.1 s stereo 44.1 kHz one whose right channel is the left * 0.7 delayed
	// by 7 samples. The decoded PCM must follow the formula (lossy codec: relative RMS error < 5%).
	{
		static const struct {
			const char *file;
			int         ch, rate, samples;
		} oggs[] = {{"mono_8k_sine.ogg", 1, 8000, 2000}, {"stereo_44k_sine.ogg", 2, 44100, 4410}};
		for (size_t i = 0; i < 2; i++) {
			size_t n;
			snprintf(path, sizeof(path), "%s/mayhem/ogg/testsuite/%s", src, oggs[i].file);
			uint8_t *b  = read_file(path, &n);
			int      ch = 0, rate = 0;
			short   *o  = NULL;
			int      s  = b ? iron_ogg_decode_memory(b, (int)n, &ch, &rate, &o) : -1;
			bool     ok = o && s == oggs[i].samples && ch == oggs[i].ch && rate == oggs[i].rate;
			double   err = 0, sig = 0;
			for (int k = 64; ok && k < s - 64; k++) {
				for (int c = 0; c < ch; c++) {
					int    j = c == 0 ? k : k - 7;
					double e = (c == 0 ? 1.0 : 0.7) * 0.5 * 32767.0 * sin(2 * M_PI * 440.0 * j / rate);
					double d = o[k * ch + c] - e;
					err += d * d;
					sig += e * e;
				}
			}
			ok = ok && sig > 0 && sqrt(err / sig) < 0.05;
			char name[96];
			snprintf(name, sizeof(name), "ogg_%s", oggs[i].file);
			check(name, ok);
			free(o);
			free(b);
		}
	}

	printf("selftest: %d failed\n", failed);
	return failed ? 1 : 0;
}
