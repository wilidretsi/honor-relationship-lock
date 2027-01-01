# Honor & Relationship Lock

![Honor & Relationship Lock](assets/banner.png)

**One key locks the criminal profile of Jason and Lucia, and their relationship.** Nothing you do changes them until you unlock them. No menu. Story mode only.

[Español más abajo](#español)

- **Hold O for 1 second:** lock or unlock.
- **Tap O:** see the state and the three values.
- **Missions:** it pauses by itself when a mission starts and comes back 10 seconds after it ends.
- It starts unlocked each time you open the game. You can change that.

## You need

- GTA VI game build **1.0.2.1**. With any other build the mod stays off.
- [VISE](https://github.com/letilav0/VISE). Tested with version 1.2.5.

**No VISE yet?** Download `VISE-Runner-Bundle-...-windows-x64.zip` from its [Releases page](https://github.com/letilav0/VISE/releases/latest), extract all of it and double-click `Install-VISE.cmd`. Open the game once to check that it works.

## Install

1. Close the game.
2. Find the folder that has `vise_core.dll`. Inside it there is a folder called `plugins`.
3. Download the zip that ends in `EN` from [Releases](../../releases/latest), extract it and copy `HonorRelationshipLock.asi` into `plugins`.
4. Open the game and load your story. The first time, a notice tells you which key to use.

![On-screen notices](assets/notices.png)

## Options

The first start creates `HonorRelationshipLock.ini` next to `vise_core.dll`. Open it with Notepad to change the key, the language (English or Spanish), how long the notice stays, and more. Restart the game after a change.

## Remove

Close the game and delete `HonorRelationshipLock.asi` and `HonorRelationshipLock.ini`. The mod adds nothing to your save.

## Good to know

- Do not use it together with another mod that locks or edits these profiles.
- It keeps your values as they are. It does not raise them.
- **"Not available"** on screen means that the mod could not start safely and blocks nothing. Usually another mod is using the same functions.
- While it is locked, the game may not show its own profile notices.
- If a mission gives points more than 10 seconds after it ends, raise `seconds_after_mission`.
- Make a copy of your save before you use any mod.

## How it works

The plugin puts hooks on the eight game functions that change these values. While locked, those calls are skipped, so the change is never written to memory. It uses no network and does not touch save files. The full source is in `src`.

---

## Español

**Una tecla bloquea el perfil criminal de Jason y Lucia, y su relación.** Hagas lo que hagas, no cambian hasta que los desbloquees. Sin menús. Solo modo historia.

- **Mantén la O 1 segundo:** bloquear o desbloquear.
- **Toca la O:** ver el estado y las tres cifras.
- **Misiones:** se pausa solo al empezar una misión y vuelve 10 segundos después de acabarla.
- Empieza sin bloquear cada vez que abres el juego. Puedes cambiarlo.

### Necesitas

- GTA VI versión **1.0.2.1**. Con otra versión, el mod no hace nada.
- [VISE](https://github.com/letilav0/VISE). Probado con la versión 1.2.5.

**¿Aún no tienes VISE?** Descarga `VISE-Runner-Bundle-...-windows-x64.zip` de su [página de descargas](https://github.com/letilav0/VISE/releases/latest), descomprímelo entero y haz doble clic en `Install-VISE.cmd`. Abre el juego una vez para ver que funciona.

### Instalar

1. Cierra el juego.
2. Busca la carpeta donde está `vise_core.dll`. Dentro hay una carpeta llamada `plugins`.
3. Descarga el zip que acaba en `ES` desde [Releases](../../releases/latest), descomprímelo y copia `HonorRelationshipLock.asi` dentro de `plugins`.
4. Abre el juego y carga tu historia. La primera vez, un aviso te dice qué tecla usar.

### Opciones

La primera vez se crea `HonorRelationshipLock.ini` junto a `vise_core.dll`. Ábrelo con el Bloc de notas para cambiar la tecla, el idioma, lo que dura el aviso y más. Reinicia el juego después.

### Quitar

Cierra el juego y borra `HonorRelationshipLock.asi` y `HonorRelationshipLock.ini`. El mod no añade nada a tu partida.

### Conviene saber

- No lo uses junto con otro mod que bloquee o edite estos perfiles.
- Mantiene tus puntos como están. No los sube.
- **"No disponible"** en pantalla significa que no pudo arrancar de forma segura y no bloquea nada. Lo normal es que otro mod use las mismas funciones.
- Mientras está bloqueado, puede que el juego no muestre sus propios avisos de perfil.
- Si una misión da puntos más de 10 segundos después de acabar, sube `seconds_after_mission`.
- Haz una copia de tu partida antes de usar cualquier mod.

---

Not affiliated with Rockstar Games or Take-Two. Made with the help of Claude (AI). MIT license. Built with the VISE SDK (MIT, © 2026 letilav0).
