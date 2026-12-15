// Texture import decoder (PNG, JPEG, HDR, ...): base/sources/iron_image.c.
#include "fuzz_util.h"
#include "iron_image.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size > 0x7fffffff) // the API takes an int length
		return -1;
	uint8_t *buf = fuzz_copy(data, size);
	int      w = 0, h = 0, comp = 0;
	iron_image_info(buf, (int)size, &w, &h, &comp);
	if (iron_image_is_hdr(buf, (int)size)) {
		float *p = iron_image_loadf(buf, (int)size, &w, &h, &comp);
		free(p);
	}
	else {
		uint8_t *p = iron_image_load(buf, (int)size, &w, &h, &comp);
		free(p);
	}
	free(buf);
	return 0;
}
