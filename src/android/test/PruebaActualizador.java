package io.github.abdicobos.divaextend;

/** La corre scripts/android-apk.ps1 en el PC, con java -ea. */
public class PruebaActualizador {
    public static void main(String[] args) {
        assert Actualizador.codigo("v0.12.0") == 1200 && Actualizador.codigo("0.10.6") == 1006;
        assert Actualizador.codigo("v1.0.0") > Actualizador.codigo("v0.99.99");
        assert Actualizador.codigo("v0.12.0") < Actualizador.codigo("v0.12.1");
        /* lo que no es una versión nunca es más nuevo */
        for (String t : new String[] { "", "dev", "v0.12", "v0.12.0-beta", "v.1.2" }) assert Actualizador.codigo(t) == 0 : t;
        System.out.println("actualizador: versiones bien");
    }
}
