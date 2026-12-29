# TEXTURE Device Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Neues Synth-Device TEXTURE: acht sparsame Noise-Modi mit Multimode-Filter und Hüllkurve.

**Architecture:** Die DSP liegt in `TextureCore`, reinem C++ ohne Arduino, damit sie am Rechner testbar ist und WAV-Hörproben erzeugt. `AudioSynthTexture` ist die dünne AudioStream-Hülle, `TextureSynth` das Device nach dem Muster von `FmSynth`.

**Tech Stack:** C++17, Teensy 4.1, Audio-Bibliothek in `lib/Audio`, PlatformIO, g++ für Tests.

**Spec:** `docs/superpowers/specs/2026-12-29-texture-device-design.md`

## Global Constraints

- Audioblock 64 Samples, 44,1 kHz. Kein `pow/exp/sin/tan/sqrt`, keine Division pro Sample; einmal pro Block ist erlaubt.
- Höchstens +2 % CPU im teuersten Modus, unter 1 KB RAM, keine Puffer, keine Globals, nichts im `loop()`.
- Gerätenummer `TEXTURE_SYNTH = 250`; eigene Devices zählen von dort abwärts. Offizielle Nummern bleiben unverändert. Tabellen `PROGMEM`, Konstruktor/Destruktor/`defParamSet` `FLASHMEM`.
- `docs/desarrollo/politica.md` gilt. Kommentare in `src/` spanisch, in `lib/Audio` englisch, wie im Bestand.
- Build nur `pio run -e teensy41`, in einer Kopie unter `~/Builds/ark-padbangers`.
- **Commit und Push nur auf Mikes ausdrücklichen Wunsch.** Darum enthalten die Tasks keine Commit-Schritte.

## Review Focus

1. Filter bei CUTOFF 0/127 und RES 127: bleibt stabil, kein NaN (Task 1).
2. Höchste Note (127) mit X = 1: Frequenzen begrenzt, kein Überlauf (Task 2).
3. MODE-Wechsel im Klang (P-Lock pro Step): kein Knacks (Task 2).
4. HOLD, dann Stop, Mute oder Pattern ohne weitere Note: Stop und Mute beenden den Klang (Task 4, am Gerät).
5. Mehrere TEXTURE-Spuren zugleich: Rauschen ist nicht identisch (Task 1).

---

### Task 1: DSP-Kern mit Filter und DUST

**Files:** Create `lib/Audio/texture_core.h`, `lib/Audio/texture_core.cpp`, `tests/host/test_texture.cpp`, `tests/host/run.sh`

**Interfaces – Produces:**

```cpp
class TextureCore {
public:
  static constexpr uint8_t MODES = 8;
  explicit TextureCore(uint32_t seed);          // seed 0 wird ersetzt
  void mode(uint8_t m);                         // begrenzt auf 0..7
  void xy(float x, float y);                    // begrenzt auf 0..1
  void pitch(float ratio);                      // 1.0 = C4
  void filter(float hz, float q, float morph);  // morph 0 LP, 0.5 BP, 1 HP
  void reset();                                 // Phasen und Filter, nicht der Seed
  void render(int16_t *out, uint32_t n);        // n Vielfaches von 64
};
```

- [x] **Step 1: Tests schreiben.** `render_all(core, seconds)` liefert einen Vektor.
  - `same_seed_repeats`: Seed 1 zweimal ergibt gleiche Samples.
  - `different_seeds_differ`: Seeds 1 und 2 haben Korrelation unter 0,1.
  - `filter_is_stable`: für hz ∈ {20, 10000}, q ∈ {0,7; 5}, morph ∈ {0; 0,5; 1}, 10 s: alle Werte endlich, kein Dauer-Vollausschlag (unter 0,1 % der Samples bei |v| ≥ 32767).
  - `lowpass_darkens`: DUST, x = 1; Energie über 5 kHz bei hz = 200 mindestens 20 dB unter der bei hz = 10000.
  - `dust_density`: x = 0, y = 0, Filter offen, 20 s: 50 bis 200 Impulse.
- [x] **Step 2:** `run.sh` baut mit `g++ -std=c++17 -O2 -Wall -Wextra` den Test, `texture_core.cpp` und die Sinustabelle aus `lib/Audio/data_waveforms.c`. Ausführen, erwartet: Fehler, Kern fehlt.
- [x] **Step 3: Kern umsetzen.** Zufall: xorshift32. Filter: trapezförmiger SVF wie `AudioSynthFM4::lowPassGate`, Koeffizienten einmal pro Block, linear gerampt. Morph: LP→BP bis 0,5, dann BP→HP.
- [x] **Step 4:** `bash tests/host/run.sh`, erwartet: alle Tests grün.

### Task 2: Die übrigen sieben Modi

**Files:** Modify `lib/Audio/texture_core.{h,cpp}`, `tests/host/test_texture.cpp`

**Interfaces – Consumes:** `TextureCore` aus Task 1. Aufbau und Bereiche: Tabelle in der Spec.

- [x] **Step 1: Tests schreiben.**
  - `all_modes_sound`: jeder Modus bei (x, y) ∈ {0; 0,5; 1}²: endlich, nicht stumm (Spitze über 300), unter 0,1 % Vollausschlag.
  - `extreme_pitch`: ratio = 48 (Note 127) und 0,03 (Note 0) bei x = 1: endlich, nicht dauerhaft übersteuert.
  - `pitch_transposes`: CLUSTER, y = 0, x = 0,3: stärkster Teilton bei ratio 2 liegt beim Doppelten (±3 %).
  - `mode_change_is_smooth`: CLUSTER → WALK im Lauf, Tiefpass 500 Hz: größter Sample-Sprung höchstens 1,5-mal der größte Sprung davor und danach.
  - `core_is_small`: `sizeof(TextureCore) < 400`.
- [x] **Step 2:** Ausführen, erwartet: neue Tests rot.
- [x] **Step 3: Modi umsetzen.** Eine Schleife pro Modus, der `switch` steht außerhalb der Sample-Schleife. Sinus aus `AudioWaveformSine`. Frequenzen auf 20 Hz–18 kHz begrenzen. Moduswechsel: 4 Blöcke aus-, 4 einblenden.
- [x] **Step 4:** `bash tests/host/run.sh`, erwartet: alle grün.

### Task 3: Pegel und Hörproben

**Files:** Create `tests/host/render_texture.cpp`; Modify `texture_core.cpp` (Pegeltabelle), `test_texture.cpp`

- [x] **Step 1: Test** `modes_are_level`: RMS der Modi 1–7 bei x = y = 0,5 und offenem Filter liegt höchstens 6 dB auseinander. DUST ist ausgenommen (Einzelimpulse).
- [x] **Step 2:** Pegeltabelle (8 Werte, `PROGMEM` mit Host-Ersatz) abstimmen, bis der Test grün ist.
- [x] **Step 3:** `render_texture` schreibt je Modus eine WAV, 12 s: erst X-Fahrt, dann Y-Fahrt, dann Filterfahrt.
- [x] **Step 4: Mike hört die acht Dateien.** Erst nach seinem Okay zu den Klängen weiter mit Task 4; Änderungswünsche laufen durch Task 2 und 3.

### Task 4: Device in die Firmware

**Files:** Create `lib/Audio/synth_texture.{h,cpp}`; Modify `src/voice.h`, `src/audioElements.h`, `src/tft.h`, `docs/mapa/devices.md`, `README.md`

**Interfaces**
- Consumes: `TextureCore`.
- Produces: `constexpr uint8_t deviceRow(uint8_t dev)`: offizielle Nummer → gleiche Zeile, 250 → erste Zeile nach den offiziellen, 249 → die nächste, unbekannt → 0 (`NO_DEVICE`).
- Produces: `AudioSynthTexture : AudioStream` mit `gate(AudioEffectExpEnvelope*)`, `amplitude(float)` und den Settern des Kerns; `TextureSynth final : SynthVoice` mit `enum param_ { mode, x, y, filtMode, ampEnvAttack, ampEnvDecay, filtFrq, filtRes }`, `void stopHold()`, `static const char *modeName(uint8_t)`.

- [x] **Step 1: Hülle.** `update()` kehrt sofort zurück, wenn `gate->isSilent()` (Muster `AudioSynthFM4::update`), und ruft dann beim nächsten Klang `reset()`. Seed aus der Objektadresse.
- [x] **Step 2: `TextureSynth`** nach dem Muster `FmSynth`, mono: `AudioSynthTexture → AudioEffectExpEnvelope`.
  - `noteOn`: Verhältnis `tuneTable[note] / tuneTable[60]`, Lautstärke `volumeTable[vel]`.
  - DECAY 0–126: `sustain(0)`, `decay(decayTable[val])`. DECAY 127: `sustain(1)`.
  - `noteOff` tut nichts. `stopHold()`: nur bei DECAY 127, `release(10)` und `ampEnv.noteOff()`.
  - `getConstModParams()` = `0b00000110` (X, Y). `getInfo()` = `IS_DEVICE | NEEDS_NOTES`. CUTOFF über `filterTable`, RES wie `NoiseSynth`.
- [x] **Step 3a: Nummern von hinten** in `src/audioElements.h`. Konstanten: `OFFICIAL_DEVICES = FM_SYNTH + 1`, `FIRST_OWN_DEVICE = 250`, `OWN_DEVICES = 1`, `MAX_DEVICES_2 = OFFICIAL_DEVICES + OWN_DEVICES`.
  - Alle Zugriffe auf `deviceName`, `deviceNameLowercase`, `deviceParamName` und `deviceMaxVar` gehen über `deviceRow()`: `audioElements.h` (`devParamName`, `devMaxVar`, Debug-Ausgabe), `sdFunctions.h` (`checkProjectIntegrity`, zweimal), `UI.h` (`listAction`), `tft.h` (Auswahlliste). Danach mit `grep` prüfen, dass kein direkter Zugriff übrig ist.
  - `static_assert`: `deviceRow(0) == 0`, `deviceRow(FM_SYNTH) == FM_SYNTH`, `deviceRow(250) == OFFICIAL_DEVICES`, `deviceRow(249) == 0`, `deviceRow(255) == 0`, `OFFICIAL_DEVICES <= FIRST_OWN_DEVICE - OWN_DEVICES + 1`, `sizeof(deviceList) == MAX_DEVICES + 1` (die Liste blendet `META_DEVICE` am Ende absichtlich aus).
- [x] **Step 3b: Registrieren** nach dem Rezept „device nuevo“ in `docs/mapa/devices.md`: Enum (`TEXTURE_SYNTH = 250`), Tabellenzeilen am Ende, `deviceList` nach `FM_SYNTH`, `deviceMeta {CAT_SYNTH, 0, 1, 0}` mit Vermerk „sin medir“, Namen, Parameternamen `{"MODE","X","Y","LP.BP.HP","ATTACK","DECAY","CUTOFF","RES"}`, Maxima `{7,127,127,126,127,127,127,127}`, `case` in `deviceConstructor`.
- [x] **Step 4: Stop und Mute.** In `stopSdOneShots(uint16_t)` zusätzlich `TEXTURE_SYNTH` → `stopHold()`; Kommentar anpassen.
- [x] **Step 5: Anzeige** in `printDeviceParamToBuffer`: Modusnamen aus der Spec, `HOLD` bei DECAY 127, sonst Formate wie `NOISE_SYNTH`.
- [ ] **Step 6:** Karte `devices.md` (mit der Regel für eigene Nummern) und README um TEXTURE ergänzen. Checkliste `ark-review` auf den Diff anwenden.
- [ ] **Step 7: Build** in `~/Builds/ark-padbangers`, vorher und nachher `teensy_size` notieren. Erwartet: SUCCESS, keine neue Warnung, RAM1-`code` überschreitet keine neue 32-KB-Grenze.

> Stand 29.12.2026: Doku geschrieben. Kompiliert und gelinkt (GCC 11.3.1, ITCM 317.704 von 327.680 Byte im aktuellen 32-KB-Raster), keine neuen Warnungen. Offen: `ark-review`, fertige `.hex`, unabhängige Prüfung. Der Build wartet auf die nächsten Features.

### Task 5: Am ARK prüfen und messen

- [ ] **Step 1:** Vorher Projekte sichern und die pb3-`.hex` bereitlegen. Mike flasht.
- [ ] **Step 2: Hörtest:** alle Modi, X/Y mit P-Lock und CONT, Track-FX dahinter, Projekt speichern und laden.
- [ ] **Step 3: HOLD:** endet bei Stop, Mute und Solo einer anderen Spur; klingt mit der nächsten Note neu an. Auch live auf den Tasten bei stehendem Sequencer, dann Stop drücken.
- [ ] **Step 4: Alte Projekte** mit NOISE und FoMo klingen unverändert. Ein Projekt und ein Track-Preset mit TEXTURE speichern und laden.
- [ ] **Step 5: CPU** jedes Modus mit `scripts/measure_cost.py` (Firmware mit `TEST_SYSEX`). Erwartet: höchstens +2 %. Werte in `coste-devices.md`, `devices.csv` und `deviceMeta` eintragen.
- [ ] **Step 6:** Mike entscheidet über Versionsnummer, Commit und Release.
