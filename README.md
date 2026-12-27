# Gravity Rush 3DS — Chapter 1

Repositorio único y principal del proyecto para Nintendo 2DS/3DS.

## Contenido
- `project/`: código fuente y configuración nativa de devkitPro.
- `.github/workflows/build.yml`: compilación automática de `.3dsx` y empaquetado CIA.
- `project/cia.rsf`: configuración de Makerom para el CIA.
- `BUILD_STATUS.txt`: estado documentado del proyecto (se actualizará con cada compilación verificada).

## Compilar
El flujo de GitHub Actions compila el proyecto con devkitARM/libctru y genera los artefactos cuando todos los pasos terminan correctamente. Revisa la pestaña **Actions** para ver el resultado real de cada ejecución.

## Repositorio consolidado
El repositorio antiguo [GravityRush3DS-CIA.](https://github.com/lenjamin710-jpg/GravityRush3DS-CIA.) no contenía código fuente ni compilaciones; solo tenía un README. Su referencia queda aquí para evitar trabajar en dos repositorios.

**Desde ahora, el desarrollo, el Chapter 1 y las compilaciones se mantienen en este repositorio.**
