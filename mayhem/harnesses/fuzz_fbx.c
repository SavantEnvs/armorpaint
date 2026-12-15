// FBX (binary and ASCII) mesh import: paint/plugins/io_fbx/io_fbx.c, plain and skinned.
#include "fuzz_util.h"
#include "iron_obj.h"

void *io_fbx_parse(char *buf, size_t size);
void *io_fbx_parse_skinned(char *buf, size_t size);

static void free_mesh(raw_mesh_t *r) {
	free(r->name);
	free(r->texa1);
	free(r->cola);
	obj_destroy(r);
}

// A call with a different size makes the parser release its cached scene; 1-2 zero bytes never parse.
static void reset(size_t size) {
	char junk[2] = {0, 0};
	io_fbx_parse(junk, size == 1 ? 2 : 1);
}

typedef void *(*parse_fn)(char *, size_t);

static void drain(parse_fn fn, char *buf, size_t size) {
	// The app calls the parser again while has_next is set.
	for (int i = 0; i < 64; i++) {
		raw_mesh_t *r = (raw_mesh_t *)fn(buf, size);
		if (r == NULL)
			break;
		bool more = r->has_next;
		free_mesh(r);
		if (!more)
			break;
	}
	reset(size);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	char *buf = (char *)fuzz_copy(data, size);
	drain(io_fbx_parse, buf, size);
	drain(io_fbx_parse_skinned, buf, size);
	free(buf);
	return 0;
}
