// Runs upstream's own minic interpreter test suite (base/tools/minic/minic_tests.c, compiled
// without NDEBUG). Each case prints "N: PASS" or "N: FAIL"; mayhem/test.sh counts them.
// minic.c leaves two hooks to its host: the app's script API (minic_register_builtins; the tests
// register every native function they use themselves) and the console logger.
#include "minic.h"
#include <stdio.h>

void minic_register_builtins(void) {}

void console_log(char *s) {
	fprintf(stderr, "%s\n", s);
}

int main(void) {
	minic_tests();
	return 0;
}
