#include <SDL3/SDL_main.h>
#include "App.h"

int main(int, char**) {
    egochess::App app;
    if (!app.init()) return 1;
    app.run();
    app.shutdown();
    return 0;
}
