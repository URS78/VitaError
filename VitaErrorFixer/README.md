# Vita Error Fixer

Homebrew para PS Vita (HENkaku / taiHEN) que ayuda con el error **C2-12828-1**
(cierre inesperado de una app, tipico en apps como PKGj o VitaDB Downloader).

## Que hace

- Busca los volcados de error `psp2core-*.psp2dmp` en `ux0:data/`.
- Intenta identificar que app fallo y muestra su nombre.
- Te deja borrar el volcado seleccionado o todos.
- Te da un consejo del siguiente paso.

## Que NO hace

- No arregla sectores danados de la tarjeta de memoria.
- No formatea ni restaura el sistema (eso es desde el Modo Seguro).
- La identificacion de la app es aproximada: lee el volcado buscando la ruta `ux0:app/<ID>`.

## Controles

| Boton | Accion |
|---|---|
| Arriba / Abajo | Elegir volcado |
| X | Borrar el seleccionado |
| Cuadrado (2 veces) | Borrar todos |
| Triangulo | Actualizar lista |
| START | Salir |

## Compilar

Necesitas [VitaSDK](https://vitasdk.org/) instalado.

```bash
mkdir build && cd build
cmake ..
make
```

El resultado es `build/VitaErrorFixer.vpk`. Instalalo con VitaShell.

### Sin instalar nada

Al subir el proyecto a GitHub, la pestana **Actions** compila el VPK sola
(`.github/workflows/build.yml`). Descargalo desde "Artifacts".

## Estado

Primera version, sin probar en consola real. Si falla, abre un Issue con el error.
