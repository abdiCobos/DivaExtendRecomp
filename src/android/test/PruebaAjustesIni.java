package io.github.abdicobos.divaextend;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/** La corre scripts/android-apk.ps1 en el PC, con java -ea. */
public class PruebaAjustesIni {
    private static String edit(String before) throws Exception {
        File f = File.createTempFile("ajustes", ".ini");
        Files.write(f.toPath(), before.getBytes(StandardCharsets.UTF_8));
        AjustesIni ini = new AjustesIni(f);
        ini.set("escala", 3);
        ini.set("idioma", "es-MX");
        ini.save();
        assert !new File(f.getPath() + ".tmp").exists();
        String after = new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8);
        assert new AjustesIni(f).get("escala", 2, 1, 3) == 3 && new AjustesIni(f).get("idioma").equals("es-MX");
        f.delete();
        return after;
    }

    private static void check(String before, String after) throws Exception {
        String got = edit(before);
        assert got.equals(after) : got;
    }

    public static void main(String[] args) throws Exception {
        /* comentarios (también los que llevan «=»), otras claves y orden, intactos */
        check("# Resolución: escala = 1\n\nescala = 2\nmando = 1,2\nidioma = \n",
              "# Resolución: escala = 1\n\nescala = 3\nmando = 1,2\nidioma = es-MX\n");
        check("# x\r\nescala=8\r\nvolumen = 5\r\n", "# x\r\nescala = 3\r\nvolumen = 5\r\nidioma = es-MX\r\n");
        check("escala = 1\nidioma = en\nescala = 2", "escala = 3\nidioma = es-MX\nescala = 3");
        check("", "escala = 3\nidioma = es-MX\n");

        File f = File.createTempFile("ajustes", ".ini");
        Files.write(f.toPath(), "escala = 8\nvolumen = alto\n60fps = 1\n60fps = 2\n".getBytes(StandardCharsets.UTF_8));
        AjustesIni ini = new AjustesIni(f);
        assert ini.get("escala", 2, 1, 3) == 3;
        assert ini.get("volumen", 100, 0, 100) == 100;
        assert ini.get("60fps", 0, 0, 2) == 2;
        assert ini.get("pantalla_ancha", 0, 0, 1) == 0 && ini.get("idioma").isEmpty();
        f.delete();
        System.out.println("AjustesIni: bien");
    }
}
