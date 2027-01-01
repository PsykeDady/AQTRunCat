# Elemento nativo nella barra di Cutefish (3.0.1)

`aqtruncat-cutefish` (cartella `cutefish/`) mostra il runner nella barra dei
menu di Cutefish con il protocollo `cutefish-status-item-v1`, al posto
dell'icona nella tray.

## Uso

- **Attivazione**: Impostazioni di AQTRunCat > *Cutefish*, oppure
  `aqtruncatctl settings set cutefishBarEnabled true`. È spento di default. La
  sezione compare solo in una sessione Cutefish con il programma installato.
- **Clic sinistro**: pannello con le metriche. **Clic destro**: menu
  (Dashboard, Impostazioni, nascondi, esci).

## Come funziona

- Usa solo `cutefish-toolkit` (finestre, D-Bus, JSON), non Qt. I dati arrivano
  da `aqtruncatd` con l'API pubblica ([backend-dbus-api-cli.md](backend-dbus-api-cli.md)).
- Lo avvia l'applicazione tray (`src/app/cutefishbar.*`) con `--managed` e ne
  legge lo standard output, una parola per riga: `ready`, `dashboard`, `quit`.
- Acceso l'interruttore nelle Impostazioni, se l'applicazione tray non gira
  viene avviata (possiede il nome D-Bus `io.github.psykedady.AQTRunCat.Tray`).
- L'icona nella tray si nasconde solo dopo `ready` e torna quando l'elemento si
  spegne o cade. Dopo 3 uscite ravvicinate non viene più riavviato; con codice
  3 (compositor senza elementi nativi) non si riprova.
- **Mostra ciò che mostra la tray**: il solo runner e, con la Metrics Bar
  attiva, le metriche scelte, nello stesso ordine, con le stesse sigle e gli
  stessi valori e tooltip. Le calcola l'applicazione tray (`MetricsBarModel`) e
  le scrive sullo standard input del programma, una riga JSON per ogni
  cambiamento (`cutefish/src/content.h`). Intanto le icone della Metrics Bar
  nella tray sono nascoste.
- Il pannello usa vetro, colori e caratteri del toolkit; larghezza, raggio e
  margini, che il toolkit non espone, sono quelli dei pannelli di Cutefish.

## Build

`AQTRUNCAT_BUILD_CUTEFISH` (ON) lo compila se CMake trova `CutefishToolkit`,
altrimenti lo salta. `install.sh`: `--cutefish` / `--no-cutefish`. I pacchetti
della CI sono costruiti senza toolkit e quindi non lo contengono.

`--max-fps N` limita l'animazione quando lo si avvia a mano.

## Limiti

- Cutefish è in sviluppo: un cambio di ABI del toolkit richiede una nuova build.
- Dock e desktop di Cutefish non hanno un punto di estensione adatto.
