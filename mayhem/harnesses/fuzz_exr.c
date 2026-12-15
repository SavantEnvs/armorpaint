// OpenEXR import (attributes, scanline offsets, compression, half floats): paint/plugins/io_exr/io_exr.c.
#include "fuzz_util.h"

void *io_exr_parse(uint8_t *buf, size_t buf_size);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	uint8_t *buf = fuzz_copy(data, size);
	io_exr_parse(buf, size);
	free(buf);
	return 0;
}
