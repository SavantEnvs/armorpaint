// SVG import (XML, paths, transforms, rasterizer): paint/plugins/io_svg/io_svg.c.
#include "fuzz_util.h"

void *io_svg_parse(char *buf);

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	char *s = fuzz_cstr(data, size);
	io_svg_parse(s);
	free(s);
	return 0;
}
