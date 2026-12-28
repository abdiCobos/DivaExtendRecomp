package io.github.abdicobos.divaextend;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** El settings.ini del juego (formato y claves en src/host/settings.c). Solo cambia las líneas de las claves
 *  que se fijan: comentarios, orden y demás claves quedan igual. */
final class AjustesIni {
    private final File file;
    private final List<String> lines;

    /** Sin archivo empieza vacío: el juego pone los valores por defecto de lo que falte. */
    AjustesIni(File file) throws IOException {
        this.file = file;
        /* Latin-1: cada byte vuelve igual al guardar, aunque el archivo no sea UTF-8 válido */
        String text = file.exists() ? new String(Files.readAllBytes(file.toPath()), StandardCharsets.ISO_8859_1) : "";
        lines = new ArrayList<>(Arrays.asList(text.split("\n", -1)));
    }

    private static boolean isKey(String line, String key) {
        int eq = line.indexOf('=');
        return eq >= 0 && line.substring(0, eq).trim().equals(key);
    }

    /** Si la clave se repite vale la última, como en el juego. */
    String get(String key) {
        String value = "";
        for (String line : lines) if (isKey(line, key)) value = line.substring(line.indexOf('=') + 1).trim();
        return value;
    }

    int get(String key, int def, int min, int max) {
        try {
            return Math.max(min, Math.min(max, Integer.parseInt(get(key))));
        } catch (NumberFormatException e) {
            return def;
        }
    }

    void set(String key, Object value) {
        String line = key + " = " + value + (lines.get(0).endsWith("\r") ? "\r" : "");
        boolean found = false;
        for (int i = 0; i < lines.size(); i++) if (isKey(lines.get(i), key)) { lines.set(i, line); found = true; }
        if (found) return;
        int last = lines.size() - 1;
        lines.add(lines.get(last).isEmpty() ? last : last + 1, line);
    }

    /** A un .tmp que luego reemplaza al archivo: un cierre a mitad deja el anterior entero. */
    void save() throws IOException {
        File tmp = new File(file.getPath() + ".tmp");
        try (FileOutputStream out = new FileOutputStream(tmp)) {
            out.write(String.join("\n", lines).getBytes(StandardCharsets.ISO_8859_1));
            out.getFD().sync();
        }
        Files.move(tmp.toPath(), file.toPath(), StandardCopyOption.ATOMIC_MOVE);
    }
}
