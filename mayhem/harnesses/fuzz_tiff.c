// TIFF import (IFDs, strips, LZW/PackBits): paint/plugins/io_tiff/io_tiff.c.
#include "fuzz_util.h"

void *io_tiff_parse(uint8_t *buf, size_t buf_size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	uint8_t *buf = fuzz_copy(data, size);
	io_tiff_parse(buf, size);
	free(buf);
	return 0;
}
