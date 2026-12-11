# Bateria

Caja de ritmos con interfaz **GTK3** escrita en **C**. Tiene 16 pads, sonidos de
batería sintetizados y **todas las teclas son configurables**.

![icono](imgs/icono.jpeg)

## Dependencias

- GTK+ 3 (desarrollo)
- SDL2 y SDL2_mixer (desarrollo)

En Debian/Ubuntu/Linux Mint:

```bash
sudo apt install build-essential pkg-config libgtk-3-dev libsdl2-mixer-dev
```

## Compilar y ejecutar

```bash
cd ~/Bateria
make
./bateria
```

También se puede instalar con `sudo make install` (queda en `/usr/local/bin`).

## Ventana Principal del Programa

![img1](imgs/img1.png)

## Uso

- **Clic izquierdo** en un pad: reproducir el sonido.
- **Clic derecho** en un pad: menú para reproducir, asignar o quitar la tecla.
- **Configurar teclas** (barra superior): actívalo y haz clic en un pad; después
  pulsa la tecla que quieras asignarle.
- En el diálogo de asignación: `Esc` cancela y `Supr` deja el pad sin tecla.
- Si asignas una tecla que ya estaba en uso, las dos se intercambian.
- Se puede asignar cualquier tecla normal (letras, números, espacio, flechas,
  F1–F12, teclado numérico…). Las teclas modificadoras solas (Ctrl, Shift,
  Alt…) no se asignan, para no interferir con combinaciones normales.
- El deslizador de la barra superior controla el volumen general.
- **Restablecer** recupera la distribución de teclas predeterminada.

### Teclas predeterminadas

| Pad | Tecla | Pad | Tecla |
| --- | --- | --- | --- |
| Bombo | Espacio | Ride | K |
| Caja | A | Palmas | L |
| Hi-hat | S | Cencerro | Z |
| Hi-hat abierto | D | Aro | X |
| Tom 1 | F | Shaker | C |
| Tom 2 | G | Conga | V |
| Tom 3 | H | Timbal | B |
| Crash | J | Bombo 808 | N |

## Configuración

Las asignaciones y el volumen se guardan automáticamente en:

```
~/.config/bateria/bateria.conf
```
## Ventana de Configuración

![img2](imgs/img2.png)

Puedes editar el archivo con un editor de texto; los nombres de teclas son los
de GDK (`space`, `a`, `Return`, `F1`, `KP_1`, …). Los caracteres sin nombre
GDK se guardan como valor hexadecimal (`0x...`).
