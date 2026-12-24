GRAVITYRUSH3DS - PROTOTIPO 3D EXPERIMENTAL

Esta version reemplaza la antigua pantalla de texto por una escena 3D
renderizada por software sobre el framebuffer de Nintendo 3DS.

LO QUE INCLUYE
- Escenario 3D de prueba con suelo, plataformas y edificios flotantes.
- Personaje humanoide 3D provisional construido con geometria simple.
- Camara en tercera persona que sigue al personaje y acompana su altura al alterar la gravedad.
- Movimiento con Circle Pad.
- Movimiento vertical de prueba con gravedad normal/alterada.
- Vista estereoscopica experimental en la pantalla superior de 3DS.
- Dialogo de prueba en pantalla inferior.

IMPORTANTE: EL PERSONAJE NO ES EL MODELO ORIGINAL DE KAT.
Todavia no se ha integrado el modelo 3D, texturas, rig, animaciones ni
escenarios originales. Esta es una primera base tecnica 3D, no un port
completo ni una reproduccion visual 1:1 de Gravity Rush. En Nintendo 2DS
se muestra sin efecto estereoscopico.

CONTROLES
- Circle Pad: mover al personaje.
- L / R: girar la camara.
- X: alternar gravedad de prueba.
- Mantener tocada la pantalla inferior: dirigir el impulso gravitatorio de Kat; izquierda/derecha orienta el rumbo y arriba/abajo inclina la direccion.
- A: avanzar al siguiente dialogo.
- Y: mostrar/ocultar dialogo.
- START: saltar la cinematica de apertura; durante el juego no cierra la aplicacion.
- HOME: abrir el menu HOME normal de la consola.

COMPILACION
El workflow de GitHub Actions compila el proyecto con devkitARM/libctru,
empaqueta un CIA y publica el CIA y el 3DSX como artefactos. La compilacion
debe completarse correctamente antes de instalar esta version.
