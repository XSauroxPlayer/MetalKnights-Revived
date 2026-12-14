# Metal Knights Revived

*[English](README.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

**Metal Knights Gold** v1.81 (KnightSoft, 1996-2009), il gioco di strategia a turni fatto di città, basi ed
eserciti, su Windows 10 e 11: niente installazione, avversari controllati dal computer, qualsiasi risoluzione, la
guida originale di nuovo leggibile e niente scritto nel registro di Windows.

![Metal Knights su Windows 11](docs/screenshot.png)

## Giocare

1. Scarica `MetalKnights-Revived.zip` dalle [release](../../releases) e scompattalo dove vuoi.
2. Avvia `Metal98.exe`.

Scegli **Start Local Game**, poi **Add Player**: oltre ai giocatori umani (a turno sullo stesso PC) puoi
aggiungere avversari del computer, Expansionist, Aggressive, Very Expansionist o Very Aggressive. Scegli uno dei
quasi 290 campi di battaglia e conquistalo. **Internet > Connect** gioca online sui server NetMetal, ancora
attivi (serve un account NetMetal).

![Avversari del computer](docs/new-game.png)

## Cosa sistema

Il `Metal98.exe` originale, non modificato, carica il nostro `winmm.dll` dalla sua cartella, che:

- tiene tutte le impostazioni in `Metal98.ini` accanto al gioco: il gioco le scriveva nel registro di Windows,
  insieme a una voce di disinstallazione sotto HKLM a ogni avvio e a un'impronta della macchina al primo accesso a
  NetMetal (Windows 10/11 le spostava in VirtualStore);
- apre la guida originale, convertita da WinHelp (che Windows 10 e 11 non hanno più) in pagine HTML;
- fa girare le finestre Apri/Salva con la loro cronologia nella cartella del gioco (`Dialogs\`) invece che nel
  registro dell'utente, e tiene le partite salvate fuori dall'elenco dei file recenti di Windows;
- salva quello che scarica Game > Upgrade Software in `downloads\` nella cartella del gioco invece che in
  AppData, e non lo avvia mai come installer;
- fa lo stesso per `KnightSpy.exe`, l'avviso dei turni NetMetal, che non viene aggiunto all'avvio di Windows;
- trova i file del gioco anche quando viene avviato da un'altra cartella.

Il gioco disegna già da solo a qualsiasi risoluzione: la finestra si può ingrandire su uno schermo grande e la
mappa la riempie (View > Zoom cambia la grandezza della mappa). La release contiene la versione Gold (giocatori
del computer) sopra la Full Release (set grafici Cartoon, Hostile, Deruvian, Old Fashion, Wargame e circa 290
mappe).

## Impostazioni

`Metal98.ini` contiene quello che il gioco teneva nel registro, una sezione per chiave: opzioni, posizione della
finestra, set grafico, account NetMetal. Cancellalo per ripartire dalle impostazioni iniziali. `mk_log.txt` nella
cartella del gioco dice cosa è successo se qualcosa non va; `MK_LOG_LEVEL=2` registra ogni accesso al registro.

## Compilare

Servono Visual Studio 2022 (C++), Python 3, 7-Zip, la Full Release `MetalKnights98CD.Zip` (dal sito ufficiale) e
la patch Gold `gold\Patch.exe` (quella che Game > Upgrade Software scarica per un account Gold). Gli installer
KnightSoft non vengono mai avviati: `tools/unpack_setup.py` li scompatta.

```
build.bat                                   :: wrapper\build\Release\winmm.dll
python tools\build.py --out game            :: cartella del gioco dalla Full Release (+ Gold se presente)
powershell -File tools\make_dist.ps1        :: dist\MetalKnights-Revived.zip
```

`tools/hlp2html.py` converte i file WinHelp 3/4 in HTML; `tools/gen_winmm_proxy.py` genera le funzioni che
passano le altre chiamate winmm alla DLL di sistema; `tools/check_build.py` dice quale edizione contiene un
installer. `NOTES.md` ha l'analisi (Ghidra) e i dettagli.

## Test

`tools/mk_ctl.ps1` avvia il gioco e lo guida un passo alla volta con messaggi alle finestre (mouse e tastiera
veri non vengono toccati), cattura le finestre con PrintWindow e può farlo girare su un desktop nascosto
(`MK_DESKTOP=<nome>`); `tools/reg_changed.ps1 <ora>` elenca le chiavi del registro dell'utente scritte da allora:

```
powershell -File tools\mk_ctl.ps1 start
powershell -File tools\mk_ctl.ps1 click 1098
powershell -File tools\mk_ctl.ps1 shot newgame
```

## Licenza

Il codice di questo repository è sotto licenza MIT (vedi `LICENSE`).
Metal Knights e i suoi dati appartengono ai rispettivi titolari dei diritti.

## Supporto

Questo progetto è gratuito. Se ti è utile, puoi [offrirmi un caffè su Ko-fi](https://ko-fi.com/xsauroxplayer).
