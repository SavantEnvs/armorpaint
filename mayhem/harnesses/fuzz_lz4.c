// LZ4 decoder for compressed layer pixels in .arm projects: base/sources/iron_lz4.c.
#include "fuzz_util.h"
#include "iron_lz4.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// The project stores the decompressed size beside the data (import_arm passes it as olen);
	// the first 3 bytes stand in for it, capped at 1 MiB.
	if (size < 3)
		return -1;
	uint32_t  olen = ((uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16) & 0xfffff;
	size_t    ilen = size - 3;
	uint8_t  *src  = fuzz_copy(data + 3, ilen);
	buffer_t  b    = {.buffer = src, .length = ilen, .capacity = ilen};
	buffer_t *out  = lz4_decode(&b, olen);
	if (out) {
		free(out->buffer);
		free(out);
	}
	uint8_t *dst = (uint8_t *)malloc(olen ? olen : 1);
	lz4_decode_blocks(src, (uint32_t)ilen, dst, olen);
	free(dst);
	free(src);
	return 0;
}
