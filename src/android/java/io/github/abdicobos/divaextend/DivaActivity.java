package io.github.abdicobos.divaextend;

import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.text.InputFilter;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.widget.EditText;
import java.io.File;
import java.util.concurrent.CountDownLatch;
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

    /** Las pantallas del sistema de la PSP (src/host/dialogos.c): elige una de las filas y devuelve su número o, sin
     *  filas, cambia el texto. null si se cancela. La llama el hilo del juego, que espera aquí. */
    public String preguntar(String rotulo, String[] filas, String texto, int limite) {
        String[] respuesta = new String[1];
        CountDownLatch listo = new CountDownLatch(1);
        runOnUiThread(() -> {
            if (isFinishing()) { listo.countDown(); return; }
            AlertDialog.Builder b = new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(rotulo).setNegativeButton(android.R.string.cancel, null).setOnDismissListener(d -> listo.countDown());
            if (filas != null) {
                b.setItems(filas, (d, i) -> respuesta[0] = String.valueOf(i));
            } else {
                EditText e = new EditText(b.getContext());
                e.setSingleLine();
                e.setFilters(new InputFilter[] { new InputFilter.LengthFilter(limite) });
                e.setText(texto);
                e.selectAll();
                e.requestFocus();   // con el foco, el teclado se abre solo
                b.setView(e).setPositiveButton(android.R.string.ok, (d, i) -> respuesta[0] = e.getText().toString());
            }
            AlertDialog d = b.create();
            d.setCanceledOnTouchOutside(false);   // un toque de más en ○ lo cerraba y se perdía lo escrito
            if (filas == null) d.getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_STATE_VISIBLE);
            d.show();
        });
        try { listo.await(); } catch (InterruptedException e) { return null; }
        return respuesta[0];
    }
}
