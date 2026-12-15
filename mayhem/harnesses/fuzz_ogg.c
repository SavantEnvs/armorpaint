// Ogg Vorbis sound import: base/sources/iron_ogg.c (iron_audio.c's decode and streaming paths).
#include "fuzz_util.h"
#define IRON_OGG_HEADER_ONLY
#include "iron_ogg.c" // header half only: the API prototypes

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size > 0x7fffffff) // the API takes an int length
		return -1;
	uint8_t *buf = fuzz_copy(data, size);
	int      ch = 0, rate = 0;
	short   *out = NULL;
	iron_ogg_decode_memory(buf, (int)size, &ch, &rate, &out);
	free(out);
	iron_ogg_t *f = iron_ogg_open_memory(buf, (int)size);
	if (f) {
		int channels = iron_ogg_channels(f);
		iron_ogg_stream_length_in_samples(f);
		float  l[512], r[512];
		float *bufs[2] = {l, r};
		for (int i = 0; i < 64 && channels > 0; i++) {
			if (iron_ogg_get_samples_float(f, channels < 2 ? channels : 2, bufs, 512) <= 0)
				break;
		}
		iron_ogg_close(f);
	}
	free(buf);
	return 0;
}
