// glTF / GLB mesh import: paint/plugins/io_gltf/io_gltf.c, called the way import_mesh does.
#include "fuzz_util.h"
#include "iron_obj.h"

void     *io_gltf_parse(char *buf, size_t size, const char *path);
buffer_t *io_gltf_skin_blob(char *buf, size_t size, const char *path);

static void free_mesh(raw_mesh_t *r) {
	free(r->name);
	free(r->texa1);
	free(r->cola);
	obj_destroy(r);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	char *buf = (char *)fuzz_copy(data, size);
	// The app calls io_gltf_parse again while has_next is set; the parser keeps the file between calls.
	for (int i = 0; i < 64; i++) {
		raw_mesh_t *r = (raw_mesh_t *)io_gltf_parse(buf, size, "input.gltf");
		if (r == NULL)
			break;
		bool more = r->has_next;
		free_mesh(r);
		if (!more)
			break;
	}
	// Release any state left behind: a call with a different size makes io_gltf_parse free the
	// cached file, and 1-2 zero bytes never parse. The next input then starts clean.
	char junk[2] = {0, 0};
	io_gltf_parse(junk, size == 1 ? 2 : 1, "reset.gltf");
	// The blob comes from ops_skin_blob_create, which stubs.c stubs to return NULL (the app's
	// version needs scene state); io_gltf_skin_blob frees its own arrays. Free it anyway, as
	// plugins.c would hand it to ops_skin_raw_mesh and drop it.
	buffer_t *blob = io_gltf_skin_blob(buf, size, "input.gltf");
	if (blob) {
		free(blob->buffer);
		free(blob);
	}
	free(buf);
	return 0;
}
