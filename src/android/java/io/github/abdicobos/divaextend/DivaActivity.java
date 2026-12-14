package io.github.abdicobos.divaextend;

import org.libsdl.app.SDLActivity;

/** SDL arranca el juego: SDL_main está en libdivart.so (src/host/main.c). */
public class DivaActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "divart" };
    }
}
