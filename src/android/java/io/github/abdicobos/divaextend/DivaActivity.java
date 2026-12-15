package io.github.abdicobos.divaextend;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import java.io.File;
import org.libsdl.app.SDLActivity;

/** SDL arranca el juego: SDL_main está en libdivart.so (src/host/main.c). */
public class DivaActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "divart" };
    }

    /* El juego está en la carpeta DivaExtendRecomp de la memoria del teléfono: para leerla hace falta
     * «Acceso a todos los archivos», que Android solo da desde sus ajustes. */
    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (!new File(getFilesDir(), "game/jp").exists() && !Environment.isExternalStorageManager()) {
            try {
                startActivity(new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                                         Uri.parse("package:" + getPackageName())));
            } catch (Exception e) {
                startActivity(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
            }
        }
    }
}
