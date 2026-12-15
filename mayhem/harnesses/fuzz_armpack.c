// Armpack decoder (.arm projects, meshes, materials, brushes): base/sources/iron_armpack.c.
#include "fuzz_util.h"
#include "iron_armpack.h"
#include "iron_map.h"

// Free what armpack_decode_to_map returns as far as its types are known: the key strings (always
// calloc'd by read_string_alloc) and the map itself. The values are type-erased (a scalar is stored
// in the pointer bits, next to strings, nested maps and typed arrays), so they cannot be told apart
// and stay allocated, as they do in the app (config.c never frees the map either). What stays is
// bounded by the input's length.
static void free_map_shallow(any_map_t *m) {
	if (m == NULL)
		return;
	for (uint32_t i = 0; i < m->keys->length; i++)
		free(m->keys->buffer[i]);
	map_free(m);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	// The armpack decoders take no length (b->length is never read) and read the root map header
	// unconditionally: the 0xdf type byte and its 32-bit entry count (armpack_decode_to_map,
	// armpack_to_json). A buffer holding that 5-byte header is their precondition.
	if (size < 5)
		return -1;
	uint8_t *copy = fuzz_copy(data, size);
	buffer_t b    = {.buffer = copy, .length = size, .capacity = size};
	char    *json = armpack_decode_to_json(&b);
	free(json);
	b            = (buffer_t){.buffer = copy, .length = size, .capacity = size};
	any_map_t *m = armpack_decode_to_map(&b);
	free_map_shallow(m);
	// The decoded struct's layout comes from the file; it is only freed, never read as a typed struct.
	b             = (buffer_t){.buffer = copy, .length = size, .capacity = size};
	void *decoded = armpack_decode(&b);
	if (decoded)
		armpack_free(decoded);
	free(copy);
	return 0;
}
