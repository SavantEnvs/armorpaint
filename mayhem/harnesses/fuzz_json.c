// JSON parser (config, themes, keymaps, node materials): base/sources/iron_json.c, through the three
// ways the app consumes JSON: json_parse (config.c, import_json_material.c), json_parse_to_map, and
// json_encode_to_armpack + armpack_decode_to_map (config.c config_from_old).
#include "fuzz_util.h"
#include "iron_armpack.h"
#include "iron_json.h"
#include "iron_map.h"

// json_parse_to_map: every key and value is a heap string (json_unescape_copy / string_alloc).
static void free_string_map(any_map_t *m) {
	for (uint32_t i = 0; i < m->keys->length; i++) {
		free(m->keys->buffer[i]);
		free(m->values->buffer[i]);
	}
	map_free(m);
}

// armpack_decode_to_map: the keys are heap strings; the values are type-erased (scalars live in the
// pointer bits), so they stay allocated, bounded by the input's length (as in fuzz_armpack.c).
static void free_map_shallow(any_map_t *m) {
	if (m == NULL)
		return;
	for (uint32_t i = 0; i < m->keys->length; i++)
		free(m->keys->buffer[i]);
	map_free(m);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	char *s = fuzz_cstr(data, size);
	void *parsed = json_parse(s); // one block; its layout follows the input, so it is not read here
	free(parsed);
	free_string_map(json_parse_to_map(s));
	buffer_t *ap = json_encode_to_armpack(s);
	if (ap) {
		uint8_t *bytes = ap->buffer;
		free_map_shallow(armpack_decode_to_map(ap));
		free(bytes);
		free(ap);
	}
	free(s);
	return 0;
}
