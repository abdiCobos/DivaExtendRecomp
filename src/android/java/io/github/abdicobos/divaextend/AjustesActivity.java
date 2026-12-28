package io.github.abdicobos.divaextend;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ComponentName;
import android.content.Intent;
import android.graphics.Insets;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.os.Process;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;
import java.io.File;
import java.io.IOException;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Los ajustes, con «atrás» desde el juego: cambia settings.ini y vuelve a abrir el juego. Va en su propio
 *  proceso (AndroidManifest.xml) para poder cerrar el del juego, que solo arranca una vez por proceso. */
public class AjustesActivity extends Activity {
    private AjustesIni ini;
    private final List<String> langs = new ArrayList<>();   /* carpetas de game/lang; "" = japonés */
    private Spinner graphics, scale, fps, lang;
    private SeekBar volume;
    private CheckBox wide;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        setContentView(R.layout.ajustes);
        if (Build.VERSION.SDK_INT >= 30)   /* desde Android 15 la pantalla llega bajo las barras y la cámara */
            findViewById(R.id.raiz).setOnApplyWindowInsetsListener((v, all) -> {
                Insets i = all.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                v.setPadding(i.left, i.top, i.right, i.bottom);
                return WindowInsets.CONSUMED;
            });

        /* la misma carpeta que elige main.c */
        File root = new File(getFilesDir(), "game/jp").exists() ? getFilesDir()
                  : new File(Environment.getExternalStorageDirectory(), "DivaExtendRecomp");
        try {
            ini = new AjustesIni(new File(root, "game/data/settings.ini"));
        } catch (IOException e) {
            Toast.makeText(this, getString(R.string.error_leer, e.getMessage()), Toast.LENGTH_LONG).show();
            finish();
            return;
        }

        graphics = findViewById(R.id.graficos);
        graphics.setSelection(ini.get("renderizador").equals("vulkan") ? 1 : 0);
        scale = findViewById(R.id.escala);
        scale.setSelection(ini.get("escala", 2, 1, 3) - 1);
        fps = findViewById(R.id.fps);
        fps.setSelection(ini.get("60fps", 0, 0, 2));
        wide = findViewById(R.id.ancha);
        wide.setChecked(ini.get("pantalla_ancha", 0, 0, 1) != 0);

        TextView volumeText = findViewById(R.id.volumen_texto);
        volume = findViewById(R.id.volumen);
        volume.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar bar, int value, boolean user) {
                volumeText.setText(getString(R.string.volumen, value));
            }
            @Override public void onStartTrackingTouch(SeekBar bar) { }
            @Override public void onStopTrackingTouch(SeekBar bar) { }
        });
        volumeText.setText(getString(R.string.volumen, 0));
        volume.setProgress(ini.get("volumen", 100, 0, 100));

        List<String> names = new ArrayList<>();
        langs.add("");
        names.add(getString(R.string.japones));
        File[] dirs = new File(root, "game/lang").listFiles(d -> new File(d, "eboot.reloc.elf").exists());
        if (dirs != null) {
            Arrays.sort(dirs);
            for (File d : dirs) {
                langs.add(d.getName());
                names.add(langName(d));
            }
        }
        lang = findViewById(R.id.idioma);
        ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        lang.setAdapter(adapter);
        lang.setSelection(Math.max(0, langs.indexOf(ini.get("idioma"))));   /* uno que no está: japonés, como el juego */

        findViewById(R.id.guardar).setOnClickListener(this::saveAndRestart);
        findViewById(R.id.volver).setOnClickListener(v -> finish());
        findViewById(R.id.salir).setOnClickListener(v -> {
            closeGame();
            finishAndRemoveTask();
        });
    }

    /** «nombre = …» de lang.ini, como en el launcher. */
    private static String langName(File dir) {
        try {
            for (String line : Files.readAllLines(new File(dir, "lang.ini").toPath()))
                if (line.startsWith("nombre = ")) return line.substring(9).trim();
        } catch (IOException e) { /* sin nombre: el de la carpeta */ }
        return dir.getName();
    }

    private void saveAndRestart(View button) {
        ini.set("renderizador", graphics.getSelectedItemPosition() == 1 ? "vulkan" : "gl");
        ini.set("escala", scale.getSelectedItemPosition() + 1);
        ini.set("60fps", fps.getSelectedItemPosition());
        ini.set("volumen", volume.getProgress());
        ini.set("idioma", langs.get(lang.getSelectedItemPosition()));
        ini.set("pantalla_ancha", wide.isChecked() ? 1 : 0);
        try {
            ini.save();
        } catch (IOException e) {
            Toast.makeText(this, getString(R.string.error_guardar, e.getMessage()), Toast.LENGTH_LONG).show();
            return;
        }
        button.setEnabled(false);   /* un segundo toque lo abriría dos veces en el mismo proceso */
        closeGame();
        /* Android tarda un momento en saber que el proceso murió; antes, abriría el juego en el que se cierra */
        button.postDelayed(() -> startActivity(
            Intent.makeRestartActivityTask(new ComponentName(this, DivaActivity.class))), 300);
    }

    /** Cierra el proceso del juego, parado mientras se ve esta pantalla. */
    private void closeGame() {
        for (ActivityManager.RunningAppProcessInfo p : getSystemService(ActivityManager.class).getRunningAppProcesses())
            if (p.pid != Process.myPid()) Process.killProcess(p.pid);
    }
}
