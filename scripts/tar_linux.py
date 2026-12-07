"""Empaqueta la carpeta del paquete de Linux en un .tar.gz con los permisos de Linux (desde Windows).

    python scripts/tar_linux.py <carpeta> <salida.tar.gz>

Windows no guarda el bit de ejecución: aquí se fija (0755 para divaex y bin/*, 0644 para el resto),
con dueño 0 y sin nombres de usuario.
"""
import os
import sys
import tarfile

EXEC = {"divaex"}


def main(folder, out):
    top = os.path.basename(os.path.normpath(folder))

    def fix(info):
        info.uid = info.gid = 0
        info.uname = info.gname = ""
        rel = info.name.split("/", 1)[1] if "/" in info.name else ""
        if info.isdir():
            info.mode = 0o755
        elif rel in EXEC or rel.startswith("bin/"):
            info.mode = 0o755
        else:
            info.mode = 0o644
        return info

    with tarfile.open(out, "w:gz") as t:
        t.add(folder, arcname=top, filter=fix)
    with tarfile.open(out) as t:   # comprobación
        modes = {m.name: m.mode for m in t.getmembers()}
    assert modes[top + "/divaex"] == 0o755, "divaex sin permiso de ejecución"


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
