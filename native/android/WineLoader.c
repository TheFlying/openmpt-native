// Takes the place of Wine's own loader, which looks for the rest of Wine next to itself. Here, that is in the folder
// of the app's data, and programs are in the folder for libraries (see Wine.cpp).

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	const char *path = getenv("WINE_NTDLL");
	void *ntdll = path ? dlopen(path, RTLD_NOW) : NULL;
	void (*start)(int, char **) = ntdll ? (void (*)(int, char **))dlsym(ntdll, "__wine_main") : NULL;
	if(start)
		start(argc, argv);
	fprintf(stderr, "Wine cannot start: %s\n", path ? dlerror() : "WINE_NTDLL is not set");
	return 1;
}
