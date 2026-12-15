// Stand-ins for the ArmorPaint app/engine functions the in-tree parsers call back into.
// The parsers themselves are compiled unmodified from base/sources and paint/plugins; only
// these GUI/GPU/console hooks (which need a running Vulkan app) are replaced.
#include "iron_array.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

int plugins_split_by = 0; // paint/sources: 0 = one mesh per object (the default import option)

volatile uint32_t harness_sink;

// Set by mayhem/selftest.c to read decoded images and PSD layer names; NULL in the fuzz targets.
void (*stub_texture_hook)(const uint8_t *px, size_t len, int width, int height, int format) = NULL;
void (*stub_layer_hook)(const char *layer_name)                                          = NULL;

// iron.h gpu_create_texture_from_bytes: the upload reads every pixel, then frees the buffer.
void *gpu_create_texture_from_bytes(void *data, int width, int height, int format) {
	static char texture;
	buffer_t   *b = (buffer_t *)data;
	if (b != NULL) {
		uint32_t s = 0;
		for (size_t i = 0; b->buffer != NULL && i < b->length; i += 61)
			s += b->buffer[i];
		if (b->buffer != NULL && b->length > 0)
			s += b->buffer[b->length - 1];
		harness_sink += s + (uint32_t)width + (uint32_t)height + (uint32_t)format;
		if (stub_texture_hook != NULL)
			stub_texture_hook(b->buffer, b->length, width, height, format);
		free(b->buffer);
		free(b);
	}
	return &texture;
}

void *gpu_create_texture_from_encoded_bytes(buffer_t *data, char *format) {
	(void)format;
	if (data != NULL && data->buffer != NULL && data->length > 0)
		harness_sink += data->buffer[data->length - 1];
	return NULL;
}

void io_psd_import_layer(char *file_name, char *layer_name, void *tex) {
	(void)file_name;
	(void)tex;
	if (layer_name)
		harness_sink += (uint8_t)layer_name[0];
	if (stub_layer_hook != NULL)
		stub_layer_hook(layer_name);
}

void console_info(char *s) {
	(void)s;
}
void console_log(char *s) {
	(void)s;
}
void console_error(char *s) {
	(void)s;
}
void iron_log(const char *format, ...) {
	(void)format;
}

// glTF external buffer URIs: a fuzz input gets no file system access.
buffer_t *iron_file_map(const char *path) {
	(void)path;
	return NULL;
}
void iron_file_unmap(buffer_t *b) {
	(void)b;
}

// One thread, so each input runs deterministically.
int iron_hardware_threads(void) {
	return 1;
}

// paint/sources/ops/ops_skin.c needs the app's scene state; skinned meshes stop at the blob.
buffer_t *ops_skin_blob_create(char *name, int vc, float *pos, float *nor, float *tex, int ic, uint32_t *ind, uint16_t *joints, float *weights, int jc,
                               int fc, float *mats, int *parents, float *heads, float *tails) {
	(void)name;
	(void)nor;
	(void)tex;
	(void)joints;
	(void)weights;
	(void)mats;
	(void)parents;
	(void)heads;
	(void)tails;
	(void)fc;
	if (pos && vc > 0)
		harness_sink += (uint32_t)pos[0];
	if (ind && ic > 0)
		harness_sink += ind[ic - 1];
	harness_sink += (uint32_t)jc;
	return NULL;
}
struct raw_mesh;
struct raw_mesh *ops_skin_raw_mesh(buffer_t *blob) {
	(void)blob;
	return NULL;
}
