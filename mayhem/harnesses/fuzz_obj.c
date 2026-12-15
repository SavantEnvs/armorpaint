// Wavefront OBJ mesh import: base/sources/iron_obj.c, called the way paint/sources/io/import_obj.c does.
#include "fuzz_util.h"
#include "iron_obj.h"

static void free_part(raw_mesh_t *part) {
	if (part->udims) {
		for (uint32_t u = 0; u < part->udims->length; u++) {
			u32_array_t *a = part->udims->buffer[u];
			if (a) {
				free(a->buffer);
				free(a);
			}
		}
		free(part->udims->buffer);
		free(part->udims);
	}
	free(part->name);
	obj_destroy(part);
}

// State kept across inputs on purpose: iron_obj.c keeps the last object name in a static
// `char str[256]` and copies it into each new part->name, with no public way to reset it. So a new
// input's first part can carry the previous input's object name. It only feeds part->name, which
// this harness frees without reading, so no parsing decision depends on it. The temp vertex
// buffers are reset by obj_parse itself when start_pos == 0.
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	if (size < 1)
		return -1;
	// The first byte picks the "split by" import option, as import_obj_parse maps it:
	// object -> 'o', material -> 'u' (usemtl), udim -> 'o' with udim tiling in a single call.
	int      mode = data[0] % 3;
	char     code = mode == 1 ? 'u' : 'o';
	bool     udim = mode == 2;
	size_t   len  = size - 1;
	uint8_t *file = fuzz_copy(data + 1, len); // the loaded blob: exactly the file bytes
	buffer_t b    = {.buffer = file, .length = len, .capacity = len};
	if (udim) {
		raw_mesh_t *part = obj_parse(&b, code, 0, true);
		if (part)
			free_part(part);
	}
	else {
		raw_mesh_t *part = obj_parse(&b, code, 0, false);
		for (int i = 0; part != NULL && i < 256; i++) {
			bool     more = part->has_next;
			uint64_t next = part->pos;
			free_part(part);
			part = more ? obj_parse(&b, code, next, false) : NULL;
		}
		if (part)
			free_part(part);
	}
	free(file);
	return 0;
}
