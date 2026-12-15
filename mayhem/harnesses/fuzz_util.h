#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Heap copy of the input, so ASan bounds every read to exactly the input bytes.
static inline uint8_t *fuzz_copy(const uint8_t *data, size_t size) {
	uint8_t *p = (uint8_t *)malloc(size ? size : 1);
	if (size)
		memcpy(p, data, size);
	return p;
}

// NUL-terminated copy: the text parsers (json, svg, obj) scan to '\0', as the app's file loader provides.
static inline char *fuzz_cstr(const uint8_t *data, size_t size) {
	char *s = (char *)malloc(size + 1);
	if (size)
		memcpy(s, data, size);
	s[size] = 0;
	return s;
}
