# Jak GlassOS spustit

## V UTM (pro tebe)

Virtuálka **GlassOS** už je v UTM připravená. Otevři UTM, vyber ji a klikni na tlačítko přehrát.
Plocha naběhne sama, heslo není potřeba.

Zatím jde o živý systém: po vypnutí se všechno uvnitř zapomene. Instalace na disk přijde později.

Na jiném Macu ji vytvoří `tests/utm-create.sh`, nebo ručně: nová virtuálka, Virtualize, Linux,
obraz `out/GlassOS.iso`, 4 GB paměti, a v nastavení displeje karta `virtio-gpu-gl-pci`.
Bez karty s „gl“ v názvu systém běží také, jen místo skla ukáže plné plochy.

Po každém novém buildu spusť `tests/utm-create.sh`, připojí do UTM nové ISO (jinak UTM hlásí „Operation not permitted“).

## Automatické testy (pro vývoj)

`tests/vm.py` spouští ISO v QEMU bez okna, dělá screenshoty, kliká a pouští příkazy uvnitř.
Seznam příkazů ukáže `tests/vm.py` bez parametrů. QEMU tu nemá GPU, takže shell naběhne v režimu
Reduced transparency. Plné sklo vynutí proměnná `GLASSOS_GLASS=full`.

`tests/app.sh apps/NAZEV` přeloží jednu aplikaci v kontejneru, pustí její testy a zkusí ji spustit.

## Co si vyzkoušet po novém buildu

1. Plocha, Dock a menu Start (klávesa Super nebo první ikona v Docku).
2. Soubory: nová složka, přejmenování, přetažení, Koš, vrácení z Koše.
3. Dvojklik na obrázek, text, `.csv`, `.xlsx` a `.docx` otevře správnou aplikaci.
4. Tabulky: `=SUM(` a označit buňky myší, graf, uložit jako `.xlsx` a znovu otevřít.
5. Code, hra Blocks, prohlížeč.

Before a release, for every app that opens files: save a file, close the app, open the file by a
double click in Files, and close it again. It must open, and must not ask about unsaved changes.
