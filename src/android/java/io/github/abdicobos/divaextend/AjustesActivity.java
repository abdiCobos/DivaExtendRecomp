package io.github.abdicobos.divaextend;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ComponentName;
import android.content.Intent;
import android.graphics.Insets;
import android.os.Bundle;
import android.os.Environment;
import android.os.Process;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import android.widget.Toast;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.Scanner;
import java.util.TreeSet;

/** Los ajustes, con «atrás» desde el juego: cambia settings.ini y vuelve a abrir el juego (la opacidad de los
 *  botones, sin reabrirlo). Va en su propio proceso (AndroidManifest.xml) para poder cerrar el del juego, que
 *  solo arranca una vez por proceso. */
public class AjustesActivity extends Activity {
    private AjustesIni ini;
    private final List<String> langs = new ArrayList<>();   /* carpetas de game/lang; "" = japonés */
    private Spinner graphics, scale, fps, lang;
    private SeekBar volume, opacity;
    private CheckBox wide;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        requestWindowFeature(Window.FEATURE_NO_TITLE);
        setContentView(R.layout.ajustes);
        /* desde Android 15 la pantalla llega bajo las barras y la cámara */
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

        volume = slider(R.id.volumen, R.id.volumen_texto, R.string.volumen, ini.get("volumen", 100, 0, 100));
        opacity = slider(R.id.opacidad, R.id.opacidad_texto, R.string.opacidad, ini.get("opacidad_botones", 50, 10, 100));

        List<String> names = new ArrayList<>();
        langs.add("");
        names.add(getString(R.string.japones));
        for (String code : langCodes(root)) {
            langs.add(code);
            names.add(langName(root, code));
        }
        lang = findViewById(R.id.idioma);
        ArrayAdapter<String> adapter = new ArrayAdapter<>(this, android.R.layout.simple_spinner_item, names);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        lang.setAdapter(adapter);
        lang.setSelection(Math.max(0, langs.indexOf(ini.get("idioma"))));   /* uno que no está: japonés, como el juego */

        String[] nueva = getIntent().getStringArrayExtra("nueva");
        if (nueva != null) {
            Button b = findViewById(R.id.actualizar);
            b.setText(getString(R.string.actualizar, nueva[0]));
            b.setOnClickListener(v -> Actualizador.ofrecer(this, nueva));
            b.setVisibility(View.VISIBLE);
        }
        findViewById(R.id.guardar).setOnClickListener(this::saveAndRestart);
        findViewById(R.id.volver).setOnClickListener(v -> finish());
        findViewById(R.id.salir).setOnClickListener(v -> {
            /* La tarea entera y antes que el proceso: si queda el juego debajo, Android lo vuelve a abrir */
            for (ActivityManager.AppTask t : getSystemService(ActivityManager.class).getAppTasks()) t.finishAndRemoveTask();
            closeGame();
        });
    }

    /** Una barra con su valor en la etiqueta. */
    private SeekBar slider(int id, int labelId, int text, int value) {
        TextView label = findViewById(labelId);
        SeekBar bar = findViewById(id);
        bar.setProgress(value);
        label.setText(getString(text, value));
        bar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar b, int v, boolean user) { label.setText(getString(text, v)); }
            @Override public void onStartTrackingTouch(SeekBar b) { }
            @Override public void onStopTrackingTouch(SeekBar b) { }
        });
        return bar;
    }

    /** Los idiomas de game/lang y los que trae la APK, que main.c arma al elegirlos (si game/jp es el japonés y no una
     *  ISO traducida, que deja base.txt: sus tablas traducen el texto japonés). */
    private TreeSet<String> langCodes(File root) {
        TreeSet<String> codes = new TreeSet<>();
        File[] dirs = new File(root, "game/lang").listFiles(d -> new File(d, "eboot.reloc.elf").exists());
        if (dirs != null) for (File d : dirs) codes.add(d.getName());
        try {
            if (!new File(root, "game/data/base.txt").exists() && !new File(root, "game/data/launcher/base.txt").exists())
                for (String f : getAssets().list("lang"))
                    if (!f.contains("_") && !f.equals("letras.txt")) codes.add(f.replace(".txt", ""));
        } catch (IOException e) { /* solo los de la carpeta */ }
        return codes;
    }

    /** «nombre = …» de su lang.ini, como en el launcher, o de la tabla de la APK si aún no está armado. */
    private String langName(File root, String code) {
        File ini = new File(root, "game/lang/" + code + "/lang.ini");
        try (Scanner in = new Scanner(ini.exists() ? new FileInputStream(ini) : getAssets().open("lang/" + code + ".txt"), "UTF-8")) {
            if (in.findWithinHorizon("(?m)^nombre = (.+)$", 0) != null) return in.match().group(1);
        } catch (IOException e) { /* sin nombre: el de la carpeta */ }
        return code;
    }

    /** La opacidad se guarda sola al dejar esta pantalla, por donde sea; el juego la relee al volver (on_return,
     *  en main.c). Lo demás solo con «Guardar y reiniciar». */
    @Override
    protected void onPause() {
        super.onPause();
        if (opacity.getProgress() == ini.get("opacidad_botones", 50, 10, 100)) return;
        ini.set("opacidad_botones", opacity.getProgress());
        save();
    }

    private boolean save() {
        try {
            ini.save();
            return true;
        } catch (IOException e) {
            Toast.makeText(this, getString(R.string.error_guardar, e.getMessage()), Toast.LENGTH_LONG).show();
            return false;
        }
    }

    private void saveAndRestart(View button) {
        ini.set("renderizador", graphics.getSelectedItemPosition() == 1 ? "vulkan" : "gl");
        ini.set("escala", scale.getSelectedItemPosition() + 1);
        ini.set("60fps", fps.getSelectedItemPosition());
        ini.set("volumen", volume.getProgress());
        ini.set("idioma", langs.get(lang.getSelectedItemPosition()));
        ini.set("pantalla_ancha", wide.isChecked() ? 1 : 0);
        ini.set("opacidad_botones", opacity.getProgress());
        if (!save()) return;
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
