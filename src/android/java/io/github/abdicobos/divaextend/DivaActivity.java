package io.github.abdicobos.divaextend;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.view.KeyEvent;
import java.io.File;
import org.libsdl.app.SDLActivity;
import org.libsdl.app.SDLControllerManager;

/** SDL arranca el juego: SDL_main está en libdivart.so (src/host/main.c). */
public class DivaActivity extends SDLActivity {
    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL3", "divart" };
    }

    /* «Atrás» (o su gesto) abre los ajustes, y el juego se para como al salir de la app. */
    @Override
    public void onBackPressed() {
        startActivity(new Intent(this, AjustesActivity.class));
    }

    /* SDL se queda la tecla y onBackPressed no se llama nunca. La de un control sí es suya. */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() != KeyEvent.KEYCODE_BACK || SDLControllerManager.isDeviceSDLJoystick(event.getDeviceId()))
            return super.dispatchKeyEvent(event);
        if (event.getAction() == KeyEvent.ACTION_UP && !event.isCanceled()) onBackPressed();
        return true;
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
