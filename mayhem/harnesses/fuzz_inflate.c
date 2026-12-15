// Inflate / zlib decoder shared by PNG, FBX, EXR and project loading: base/sources/iron_zip.c.
#include "fuzz_util.h"
#include "iron_zip.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 1)
		return -1;
	bool      raw  = data[0] & 1; // raw deflate or zlib-wrapped: the app uses both
	size_t    ilen = size - 1;
	uint8_t  *src  = fuzz_copy(data + 1, ilen);
	buffer_t  b    = {.buffer = src, .length = ilen, .capacity = ilen};
	buffer_t *out  = iron_inflate(&b, raw);
	if (out) {
		free(out->buffer);
		free(out);
	}
	size_t   cap = 1 << 20;
	uint8_t *dst = (uint8_t *)malloc(cap);
	if (raw)
		iron_zip_inflate(dst, cap, src, ilen);
	else
		iron_zip_zinflate(dst, cap, src, ilen);
	free(dst);
	free(src);
	return 0;
}
