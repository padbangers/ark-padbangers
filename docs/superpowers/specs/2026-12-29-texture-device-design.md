# TEXTURE: Noise-Device für den ARK (Design)

Status: Ansatz und Design von Mike am 29.12.2026 im Chat freigegeben. Mit „(Vorschlag)“ markierte Werte sind Festlegungen von Claude.

## Ziel

Ein Noise-Generator mit Filter für Texturen, angelehnt an die Ideen des Befaco Noise Plethora, sparsam genug für mehrere Spuren.

**Kein Ziel:** 1:1-Port des Plethora, Stereo, eingebauter Hall, eigene Grafikseite, Änderungen am vorhandenen NOISE.

## Verhalten

- Name `TEXTURE` / `Texture`, in der Liste direkt nach FoMo (Synths).
- Spielt über Steps. Die Note transponiert die tonalen Modi, C4 (60) ist neutral. Velocity steuert die Lautstärke.
- DECAY ganz auf (127) zeigt `HOLD`: Der Klang bleibt bis zur nächsten Note stehen. **Stop und Mute beenden ihn** (Vorschlag, sonst liefe er nach Stop weiter).
- X und Y sind pro Step (P-Lock) und fortlaufend (CONT) modulierbar.
- Ohne klingende Note rechnet der Baustein nichts.

| Seite | E1 | E2 | E3 | E4 |
|---|---|---|---|---|
| 1 | MODE (0–7) | X | Y | LP.BP.HP (0–126) |
| 2 | ATTACK | DECAY | CUTOFF | RES |

Startwerte (Vorschlag): MODE 0, X 64, Y 40, LP.BP.HP 0, ATTACK 8, DECAY 68, CUTOFF 110, RES 20.

## Die acht Modi

x und y laufen von 0 bis 1, `p` ist der Transpositionsfaktor der Note. Die Bereiche sind Vorschläge, das Ohr entscheidet.

| Nr | Name | X | Y | Aufbau |
|---|---|---|---|---|
| 0 | DUST | Dichte, 5 Impulse/s bis volles Rauschen (exponentiell) | Länge der Knackser, 1 Sample bis 5 ms | Zufallsimpulse mit Abklingen |
| 1 | S&H | Taktrate 30 Hz–16 kHz · p | Unregelmäßigkeit des Takts, 0–100 % | gehaltene Zufallswerte |
| 2 | GATE | Pulsrate 1–400 Hz · p | Pulsbreite 5–95 % | Rauschen mal zwei Pulse (1 : 1,37) |
| 3 | RESO | Modulatorfrequenz 20 Hz–8 kHz · p | Modulationstiefe 0,3–5 Oktaven | Rauschen durch SVF (Q 3), Eckfrequenz von Sinus moduliert |
| 4 | RADIO | Grundfrequenz 20 Hz–2,5 kHz · p | Kreuzmodulation 0–100 % | zwei Pulspaare, die sich gegenseitig in der Frequenz modulieren |
| 5 | RING | Grundfrequenz 30 Hz–4 kHz · p | Verhältnis 1,01–7,3 und Rückkopplung | zwei Rechtecke, Produkt moduliert Oszillator 1 |
| 6 | CLUSTER | Grundfrequenz 40 Hz–6 kHz · p | FM-Tiefe | sechs Sinus in unharmonischen Verhältnissen, ein gemeinsamer Modulator |
| 7 | WALK | Bereich der Wanderung 50 Hz–4 kHz · p | Schrittweite pro Block | vier Pulswellen mit zufällig wandernder Tonhöhe |

Der Code wird neu geschrieben. Vom Plethora stammen nur die Ideen; dessen Lizenztexte (CC BY-NC-SA 3.0, Plugins laut README CC BY-SA 4.0) werden so nicht mit der ARK-Lizenz vermischt.

**Beim Bau festgelegt (29.12.2026):**

- CUTOFF reicht bis 17 kHz (`filterTable` × 1,7) statt 10 kHz, sonst fehlen dem Rauschen die Höhen.
- Jeder Klang beginnt sofort mit einem Wert. Sonst blieben DUST und S&H bei kleinem X nach der Note erst still.
- RESO: Die Note verschiebt auch die Filtermitte (900 Hz). RESO steht nie ganz still, damit X immer wirkt.
- RING biegt hohe Frequenzen Richtung 9 kHz ab, darüber bliebe nur Aliasing.
- Der Ausgang sättigt weich statt hart zu clippen.

## Ansätze

1. **Ein eigener Audio-Baustein, der nur den aktiven Modus rechnet (gewählt).** Wenig RAM, keine Mixer und Kabel. Preis: Modi neu schreiben und abstimmen.
2. **Plethora-Plugins übernehmen.** Originalklang, aber bis 16 Oszillatoren, Freeverb oder ca. 25 KB Puffer pro Spur.
3. **NOISE erweitern.** Am wenigsten Arbeit, ändert aber gespeicherte Projekte.

## Grenzen

- Ziel CPU: höchstens +2 % je Spur im teuersten Modus (Teensy ohne Overclock). Schätzung 1–2 %, noch nicht gemessen.
- Ziel RAM: unter 1 KB je Instanz, keine Puffer.
- Keine Änderung an EEPROM, vorhandenen Devices oder Enum-Nummern. Nichts Neues im `loop()`.
- **Gerätenummern (Wunsch von Mike):** Eigene Devices bekommen Nummern von hinten: TEXTURE 250, das nächste 249 usw. Offizielle Devices wachsen von vorn weiter (zuletzt `FM_SYNTH` = 34). 251–255 bleiben als Reserve frei, u. a. weil 255 oft als Sonderwert dient. Die Tabellen wachsen nur um eine Zeile je eigenem Device; eine kleine Funktion übersetzt Nummer in Zeile.
- **Offizielle Firmware:** Sie kennt die 250 nicht und lädt die Spur ohne Device und FX (`default` in `deviceConstructor`). Wird das Projekt dort gespeichert, ist TEXTURE in dieser Spur verloren.
