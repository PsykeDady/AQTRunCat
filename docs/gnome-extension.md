# AQTRunCat — Estensione per GNOME Shell (3.0.0)

GNOME non ha una tray e non carica i Plasmoid: fino alla 2.3.5 AQTRunCat vi
girava senza essere visibile. L'estensione `aqtruncat@psykedady.github.io`
mostra nella barra superiore le **stesse informazioni del widget Plasma**,
come client della stessa API D-Bus. Backend, API (1) e schema non cambiano.

![Runner e popup nella barra di GNOME](gnome-extension/popup.png)

Versione dichiarata e verificata: **GNOME Shell 51**. GNOME non carica
un'estensione che non dichiara la versione in uso, perciò ogni nuova versione
va provata e poi aggiunta a `shell-version`.

## 1. Uso

1. `./install.sh` (o `--local`): se trova GNOME 51 installa anche l'estensione.
2. Aprire le impostazioni di AQTRunCat e premere **Enable Extension**.
   L'installer non la attiva da solo, come non aggiunge il widget ai pannelli
   di Plasma.
3. Uscire e rientrare nella sessione (pulsante **Log Out…**): su Wayland
   GNOME cerca le estensioni nuove solo al login.

In alternativa, dopo il login: `gnome-extensions enable
aqtruncat@psykedady.github.io`, oppure l'app *Estensioni*.

**Sezione *GNOME Extension* delle impostazioni** (`src/app/gnomeextension.cpp`).
Compare solo su GNOME con l'estensione installata. Un avviso giallo dice che
cosa manca (login, abilitazione, estensioni di GNOME tutte spente, errore,
versione non supportata); il pulsante abilita o disabilita. Se la Shell
conosce già l'estensione, l'effetto è immediato
(`org.gnome.Shell.Extensions`). Prima del login la Shell la rifiuterebbe:
la scelta è scritta con `gsettings` in `enabled-extensions` (e tolta da
`disabled-extensions`), che GNOME legge al login.

L'applicazione tray non serve: con `./install.sh -na` non parte al login. Il
backend parte da solo via D-Bus. Dopo un aggiornamento GNOME continua a usare
il codice già caricato fino al login successivo.

## 2. Corrispondenza con il Plasmoid

| Plasmoid | Estensione |
|---|---|
| Runner nel pannello, colore del testo, velocità dal backend | uguale, alto 20 px logici |
| Tooltip CPU/RAM/swap | uguale, dopo 500 ms |
| Popup: metriche built-in, integrazioni, Custom Metrics, gruppi, barre, avvisi | uguale, in un menu nativo |
| Clic sull'icona: aggiorna metrica o gruppo | uguale |
| Backend assente: runner fermo e attenuato, messaggio, *Retry* | uguale |
| Configurazione *Appearance* | preferenze, pagina *Extension* (GSettings `org.gnome.shell.extensions.aqtruncat`) |
| Configurazione *AQTRunCat* | preferenze, pagina *AQTRunCat* (impostazioni condivise, nel backend) |

Non c'è l'equivalente del widget sul desktop: GNOME non ha widget.

## 3. Struttura

| File in `gnome-extension/` | Ruolo |
|---|---|
| `extension.js` | pulsante nella barra, tooltip, apertura del popup |
| `prefs.js` | preferenze (libadwaita) |
| `lib/backend.js` | client D-Bus: attivazione, delta, attesa di 3 s, nuovi tentativi da 3 a 30 s |
| `lib/runner.js` | fotogrammi e animazione |
| `lib/popup.js`, `lib/tooltip.js`, `stylesheet.css` | interfaccia |
| `schemas/` | opzioni proprie dell'estensione |
| `assemble.cmake` | composizione nel build tree |

**Logica condivisa.** `lib/logic.js` non sta nel repository: il build lo
genera da `plasmoid/package/contents/code/logic.js`, togliendo
`.pragma library` e aggiungendo gli `export`. Testi, ordine, righe e stati
hanno quindi una sola fonte. In quel file si possono usare solo JavaScript
standard e funzioni pure.

**Cura per la sessione.** Il codice gira dentro GNOME Shell:

- tutte le chiamate D-Bus sono asincrone;
- a popup e tooltip chiusi le metriche non vengono elaborate;
- i fotogrammi sono decodificati e colorati una volta sola;
- il timer si ferma quando il runner non è visibile, l'animazione è spenta o
  il backend manca;
- `disable()` rimuove timer, segnali e attori.

## 4. Installazione e pacchetti

- CMake: `AQTRUNCAT_INSTALL_GNOME_EXTENSION` (ON). Serve solo
  `glib-compile-schemas` (GLib); se manca, l'estensione non viene creata.
- Destinazione: `share/gnome-shell/extensions/aqtruncat@psykedady.github.io`.
- `install.sh` cerca `gnome-shell` nel `PATH` e confronta la versione
  principale con `shell-version`. `--gnome-extension` fallisce, senza
  modificare nulla, se GNOME manca o non è supportato;
  `--no-gnome-extension` non la installa e rimuove quella già installata.
- I pacchetti Arch, Debian e RPM la includono sempre; `gnome-shell` è una
  dipendenza facoltativa.

## 5. Test automatici

- `gnomeclient`: client e logica generata con `gjs`, contro l'`aqtruncatd`
  del build attivato da un bus privato (delta, impostazioni, errori, perdita e
  ritorno del backend, `destroy()`).
- `gnomeshell`: l'estensione in una vera GNOME Shell *headless*, con home e
  bus propri (animazione, popup, gruppi, righe non sovrapposte, backend perso
  e ritrovato, tre cicli disattiva/attiva, nessun messaggio nel log). Con
  `KEEP_SCREENSHOTS=1` conserva le immagini.
- `gnomeextension`: la sezione delle impostazioni, con una Shell e un
  `gsettings` finti su un bus privato.
- `installer`: rilevamento, opzioni, installazione, rimozione.

I test vengono registrati solo dove esistono `gjs` e una GNOME Shell
supportata.

## 6. Validazione (2026-12-29)

Fedora 45, GNOME Shell 51.0, sessione headless isolata, immagini controllate a
vista: stile scuro e chiaro, scala 200 %, runner monocromatico e a colori,
gruppi con avvisi ed errori, integrazione Codex con dati di prova, categorie
nascoste, tooltip, clic per aggiornare, backend avviato dopo l'estensione, le
due pagine delle preferenze.

Costo misurato per il processo `gnome-shell` (rendering software, una misura
di 10 s per caso): circa 1,8 % di un core con il runner animato, 1,0 % con
l'animazione spenta.

Sessione reale dell'utente (GNOME 51, Wayland): l'estensione funziona dopo il
login. Abilitazione dalle impostazioni prima del login: provata con una Shell
isolata, riavviata al posto del login.

**Non verificato:** più monitor, sospensione, GNOME diverso dalla 51, i pacchetti nativi costruiti
con l'estensione.

## 7. Risoluzione dei problemi

| Sintomo | Rimedio |
|---|---|
| `gnome-extensions enable` dice che l'estensione non esiste | abilitarla dalle impostazioni di AQTRunCat, oppure uscire e rientrare prima di usare il comando |
| "Backend not running" | `aqtruncatctl status`; con un prefisso non standard, aggiungere `PREFIX/share` a `XDG_DATA_DIRS` |
| Errori dell'estensione | `journalctl --user -b -o cat _COMM=gnome-shell \| grep aqtruncat` |
