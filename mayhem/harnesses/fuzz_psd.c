// Photoshop PSD import (layers, masks, RLE channels): paint/plugins/io_psd/io_psd.c.
#include "fuzz_util.h"

void *io_psd_parse(uint8_t *buf, size_t buf_size, const char *file_name);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	uint8_t *buf = fuzz_copy(data, size);
	io_psd_parse(buf, size, "input.psd");
	free(buf);
	return 0;
}
