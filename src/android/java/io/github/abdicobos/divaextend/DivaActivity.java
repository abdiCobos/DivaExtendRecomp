package io.github.abdicobos.divaextend;

import android.app.AlertDialog;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.provider.Settings;
import android.text.InputFilter;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.Toast;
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

    /** Cuándo se instaló esta versión, en segundos: main.c rehace el idioma si es de antes. */
    @Override
    protected String[] getArguments() {
        try {
            return new String[] { String.valueOf(getPackageManager().getPackageInfo(getPackageName(), 0).lastUpdateTime / 1000) };
        } catch (PackageManager.NameNotFoundException e) { return new String[0]; }
    }

    private String[] nueva;   /* la versión nueva (Actualizador.buscar), si la hay */

    /** La primera vez que aparece una versión, pregunta; después basta un mensaje: sigue en los ajustes. */
    private void avisar(String[] v) {
        nueva = v;
        if (v == null || isFinishing()) return;
        SharedPreferences p = getPreferences(MODE_PRIVATE);
        if (v[0].equals(p.getString("avisada", ""))) {
            Toast.makeText(this, getString(R.string.version_nueva_corta, v[0]), Toast.LENGTH_LONG).show();
            return;
        }
        p.edit().putString("avisada", v[0]).apply();
        Actualizador.ofrecer(this, v);
    }

    /* «Atrás» (o su gesto) abre los ajustes, y el juego se para como al salir de la app. */
    @Override
    public void onBackPressed() {
        startActivity(new Intent(this, AjustesActivity.class).putExtra("nueva", nueva));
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
        new Thread(() -> {
            String[] v = Actualizador.buscar(this);
            runOnUiThread(() -> avisar(v));
        }).start();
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
