package io.github.abdicobos.divaextend;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.util.Log;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.math.BigInteger;
import java.net.HttpURLConnection;
import java.net.URL;
import java.security.MessageDigest;
import java.util.Scanner;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.zip.ZipFile;
import org.json.JSONArray;
import org.json.JSONObject;

/** Las versiones nuevas de la app: las busca en los Releases de GitHub, como el launcher del PC, y las instala con el
 *  instalador de Android, que solo acepta una APK con la misma firma que esta. Es un ContentProvider porque el
 *  instalador lee la APK de una dirección content://. */
public class Actualizador extends ContentProvider {
    private static final String API = "https://api.github.com/repos/abdiCobos/DivaExtendRecomp/releases/latest";
    private static final String DESCARGAS = "https://github.com/abdiCobos/DivaExtendRecomp/releases/download/";
    private static final String TIPO = "application/vnd.android.package-archive";

    /** La última versión, si es más nueva que esta: su etiqueta, la dirección de su APK y el SHA-256. Si no la hay (o no
     *  hay internet), null. No en el hilo de la pantalla. */
    static String[] buscar(Context c) {
        try (Scanner in = new Scanner(abrir(API).getInputStream(), "UTF-8").useDelimiter("\\A")) {
            JSONObject r = new JSONObject(in.next());
            String tag = r.getString("tag_name");
            if (codigo(tag) <= c.getPackageManager().getPackageInfo(c.getPackageName(), 0).getLongVersionCode()) return null;
            JSONArray a = r.getJSONArray("assets");
            for (int i = 0; i < a.length(); i++) {
                String url = a.getJSONObject(i).getString("browser_download_url"), sha = a.getJSONObject(i).optString("digest");
                if (url.startsWith(DESCARGAS) && url.endsWith(".apk") && sha.startsWith("sha256:"))
                    return new String[] { tag, url, sha.substring(7) };
            }
        } catch (Exception e) {
            Log.i("DivaExtend", "sin versiones nuevas: " + e);
        }
        return null;
    }

    /** «v0.12.3» -> 1203, como el versionCode de android-apk.ps1; 0 si no es una versión. */
    static int codigo(String tag) {
        Matcher m = Pattern.compile("v?(\\d+)\\.(\\d+)\\.(\\d+)").matcher(tag);
        return m.matches() ? Integer.parseInt(m.group(1)) * 10000 + Integer.parseInt(m.group(2)) * 100 + Integer.parseInt(m.group(3)) : 0;
    }

    /** Pregunta si instalar la versión `v` (la de buscar) y, si se acepta, la descarga y abre el instalador. */
    static void ofrecer(Activity a, String[] v) {
        mostrar(dialogo(a).setMessage(R.string.version_nueva).setNegativeButton(R.string.ahora_no, null)
            .setPositiveButton(a.getString(R.string.actualizar, v[0]), (x, i) -> {
                AlertDialog d = mostrar(dialogo(a).setMessage(a.getString(R.string.descargando, 0)).setNegativeButton(android.R.string.cancel, null));
                new Thread(() -> {
                    Runnable fin = descargar(a, v, d);
                    a.runOnUiThread(() -> {
                        if (a.isDestroyed()) return;
                        d.dismiss();
                        fin.run();
                    });
                }).start();
            }));
    }

    /** Descarga la APK y la comprueba; `d` muestra el avance, y cerrarlo la cancela. Devuelve lo que toca hacer después. */
    private static Runnable descargar(Activity a, String[] v, AlertDialog d) {
        try {
            HttpURLConnection h = abrir(v[1]);
            MessageDigest sha = MessageDigest.getInstance("SHA-256");
            long total = h.getContentLengthLong(), n = 0;
            try (InputStream in = h.getInputStream(); OutputStream out = new FileOutputStream(apk(a))) {
                byte[] b = new byte[1 << 16];
                for (int k; (k = in.read(b)) > 0 && d.isShowing(); ) {
                    out.write(b, 0, k);
                    sha.update(b, 0, k);
                    n += k;
                    int p = (int) (n * 100 / Math.max(n, total));
                    a.runOnUiThread(() -> d.setMessage(a.getString(R.string.descargando, p)));
                }
            }
            if (!d.isShowing()) return () -> { };
            if (!String.format("%064x", new BigInteger(1, sha.digest())).equalsIgnoreCase(v[2])) throw new IOException("SHA-256");
            /* INSTALL_PACKAGE y no VIEW: con VIEW se cuelan otras apps que dicen abrir APK, y Android pregunta con cuál.
             * CLEAR_TASK: si se dejó a medias (la página del permiso), que empiece de nuevo. */
            Intent abre = new Intent(Intent.ACTION_INSTALL_PACKAGE)
                .setDataAndType(Uri.parse("content://" + a.getPackageName() + ".apk/DivaExtendRecomp-" + v[0] + ".apk"), TIPO)
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
            Runnable instalar = () -> {
                try { a.startActivity(abre); }
                catch (ActivityNotFoundException e) { a.startActivity(abre.setAction(Intent.ACTION_VIEW)); }   /* está en desuso desde Android 10 */
                /* Al instalar, Android cierra esta app. Si es lo que se ve detrás, la pantalla gira en ese momento, el
                 * instalador se reinicia a medias y dice «No se instaló la app» aunque sí se instaló. */
                a.moveTaskToBack(true);
            };
            if (juego(apk(a).getPath()) == juego(a.getPackageCodePath())) return instalar;
            return () -> mostrar(dialogo(a).setMessage(R.string.exportar_otra_vez).setNegativeButton(R.string.ahora_no, null)
                .setPositiveButton(a.getString(R.string.actualizar, v[0]), (x, i) -> instalar.run()));
        } catch (Exception e) {
            Log.w("DivaExtend", e);
            return () -> mostrar(dialogo(a).setMessage(a.getString(R.string.error_actualizar, e.getMessage())).setPositiveButton(android.R.string.ok, null));
        }
    }

    /** Lo que una versión de la app y el juego que exporta el PC tienen que compartir (lo pone android-apk.ps1). */
    private static long juego(String apk) throws IOException {
        try (ZipFile z = new ZipFile(apk)) { return z.getEntry("assets/juego.txt").getCrc(); }
    }

    private static HttpURLConnection abrir(String url) throws IOException {
        HttpURLConnection h = (HttpURLConnection) new URL(url).openConnection();
        h.setConnectTimeout(10000);
        h.setReadTimeout(20000);
        h.setRequestProperty("User-Agent", "DivaExtendRecomp");   // el de Android dice el modelo del teléfono
        return h;
    }

    private static AlertDialog.Builder dialogo(Activity a) {
        return new AlertDialog.Builder(a, android.R.style.Theme_DeviceDefault_Dialog_Alert);
    }

    private static AlertDialog mostrar(AlertDialog.Builder b) {
        AlertDialog d = b.create();
        d.setCanceledOnTouchOutside(false);   // sale mientras se juega: un toque en ○ lo cerraba
        d.show();
        return d;
    }

    private static File apk(Context c) { return new File(c.getCacheDir(), "nueva.apk"); }

    /* El proveedor: solo la APK descargada, y solo al instalador (exported=false y el permiso del Intent). */
    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri uri) { return TIPO; }
    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        return ParcelFileDescriptor.open(apk(getContext()), ParcelFileDescriptor.MODE_READ_ONLY);
    }
    @Override public Cursor query(Uri uri, String[] columns, String where, String[] args, String order) {
        MatrixCursor c = new MatrixCursor(columns != null ? columns : new String[] { OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE });
        c.newRow().add(OpenableColumns.DISPLAY_NAME, uri.getLastPathSegment()).add(OpenableColumns.SIZE, apk(getContext()).length());
        return c;
    }
    @Override public Uri insert(Uri uri, ContentValues v) { return null; }
    @Override public int update(Uri uri, ContentValues v, String where, String[] args) { return 0; }
    @Override public int delete(Uri uri, String where, String[] args) { return 0; }
}
