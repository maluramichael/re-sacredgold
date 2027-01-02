# Modul audio: Ton, Musik, Tonprofile (Meilenstein 11)

Ordner `engine/audio/`, Test `tests/test_audio.cpp`, Prüfansicht `app/preview_audio.cpp`. Eigene Ausgabe über DirectSound 8, MP3 über den ACM-Codec von Windows, kein Miles (`mss32.dll`, `mssmp3.asi` bleiben unbenutzt), kein Code aus `Sacred.exe`, keine fremde Bibliothek. Bauweise (Mischer, DirectSound-Ringpuffer, Sperren) wie re-gruntz `engine/audio`, für Sacred neu geschrieben.

## Aufbau

| Datei | Inhalt |
|---|---|
| `wave.h/.cpp` | `WaveFile::parse` (RIFF/WAVE, unbekannte Blöcke übersprungen), `decode_wave` (PCM 8/16 Bit, IMA-ADPCM, eigene Umsetzung), `decode_ima_block`, `SoundClip` (16 Bit verschränkt), `encode_wav` |
| `mp3.h/.cpp` | `parse_mp3_header`, `find_first_mp3_frame` (überspringt Nullbytes und Reste), `count_mp3_frames`, `acm_mp3_available`, `Mp3Decoder` (ACM, Push-Betrieb), `decode_mp3` (ganzer Eintrag) |
| `stream.h/.cpp` | `PcmStream` (Schnittstelle für gestreamte Quellen), `Mp3FileStream` (Datei in 32-KB-Stücken lesen, über ACM dekodieren, zurückspulbar) |
| `mixer.h/.cpp` | `Mixer`: Software-Mischer, 32 Stimmen, 16 Bit Stereo 44.100 Hz, Lautstärke, Panorama, Schleife, lineares Umrechnen der Abtastrate, Ströme; `miles_gains` (Pegelkurve von Miles). Kennt kein Gerät, fadensicher |
| `audio_device.h/.cpp` | `AudioDevice`: DirectSound 8, Ringpuffer 500 ms, eigener Faden füllt alle 10 ms rund 100 ms voraus; ohne Soundkarte still weiter |
| anvil `re/lock.h`, `re/com_ptr.h` | `re::Lock`/`re::LockGuard` (XP-tauglich), besitzender `re::ComPtr` |

Die Leser der Spieldaten zum Ton (`sound_pak`, `sound_profile_pick`, `sound_bank`, `sound_names`, `music_table`) liegen in `engine/gamedata` ([module-gamedata.md](module-gamedata.md)).

Abhängigkeiten: `audio` → `core`. `audio` kennt weder Spieldaten noch Welt noch Spiellogik.

## API (Kurzfassung)

```cpp
#include "audio/audio_device.h"
#include "gamedata/sound_bank.h"

SoundBank bank(vfs);                               // sound.pak, sndProfiles.pak
AudioDevice audio(window.handle());                // wirft nie wegen fehlender Soundkarte
SoundHandle h = audio.play(bank.clip(1020));       // Ton nach Kennung, nullptr-Clip spielt nicht (Rückgabe 0)
uint16_t id = bank.pick(102, 1, rand());           // footsteps_hero_male, FOOTSTEP_GRASS, Platz rand() & 7
audio.play(bank.clip(id), 0.7f, false, -0.3f);     // Lautstärke, Panorama -1..1
audio.mixer().set_gains(h, miles_gains(0.5f, 0.5f));  // Pegel wie Miles (v^(5/3), Panorama^0.3)
SoundHandle m = audio.play_stream(bank.open_music(6560), 1.0f, true);  // MUSIC_WOOD01 gestreamt, Schleife
audio.mixer().stop(m); audio.mixer().playing(h); audio.mixer().set_master_volume(0.8f);
```

- Ein `update()` im Spielfaden ist nicht nötig, der Tonfaden mischt selbst. Alle Aufrufe des Mischers sind fadensicher; `SoundBank::clip` ebenso.
- Sind 32 Stimmen belegt, verdrängt ein neuer Ton den ältesten ohne Schleife; laufen nur Schleifen, bleibt der neue stumm.
- Ohne MP3-Codec gibt `clip()` für MP3-Einträge nullptr (einmal im Log), Musikströme liefern sofort ihr Ende, das Spiel läuft still weiter.

## Formate

Datensatz: GOG 2.28, entpackt unter `.local/game`, geprüft am 05.12.2026 mit `tests/test_audio.cpp` und Probeauswertungen in Python (nicht im Repo). "Belegt" heißt: am Datensatz nachgezählt.

### sound.pak (belegt)

| Feld | Befund |
|---|---|
| Container | gemeinsamer PAK-Aufbau (`assets/pak.h`), Kennung `SND`, Version 1, 50.000 Plätze |
| belegt | 6.598 Plätze, Kennungen 2 bis 21.616; die übrigen 43.402 Verzeichniseinträge sind ganz null |
| Daten | lückenlos von 600.256 (= 0x100 + 50.000 x 12) bis zum Dateiende, `size` = Länge auf der Platte |
| `flags` 32 | RIFF/WAVE, 3.194 Einträge |
| `flags` 33 | MP3 ohne Container, 3.404 Einträge (Kennungen 16.300 bis 21.616) |
| andere `flags` | keine |

Kennung des Tons = Verzeichnisplatz (OpenSacred `docs/02-data-formats.md` §10.2, belegt durch die Treffer der Profile, siehe unten).

### WAV (belegt, alle 3.194 dekodiert)

| Anzahl | Format |
|---|---|
| 1.772 | PCM 16 Bit mono 44.100 Hz |
| 35 | PCM 16 Bit stereo 44.100 Hz |
| 15 | PCM 16 Bit mono 22.050 Hz |
| 1 | PCM 16 Bit stereo 22.050 Hz |
| 1 | PCM 16 Bit mono 16.000 Hz |
| 1 | PCM 8 Bit mono 11.025 Hz |
| 1.342 | IMA-ADPCM mono 44.100 Hz, Blockgröße 1.024 (2.041 Werte je Block) |
| 10 | IMA-ADPCM mono 44.100 Hz, Blockgröße 256 (505 Werte) |
| 13 | IMA-ADPCM stereo 44.100 Hz, Blockgröße 2.048 (2.041 Werte) |
| 4 | IMA-ADPCM mono 22.050 Hz, Blockgröße 512 (1.017 Werte) |

- RIFF-Größe + 8 = Eintragsgröße bei allen 3.194.
- Blockfolgen: `fmt fact data` (1.338), `fmt PAD data` (466), `fmt data` (455), `fmt INFO data` (352, `INFO` auf oberster Ebene statt in `LIST`), `fmt data LIST` (238), `fmt INFO PAD data` (228), `fmt LIST PAD data` (104), seltener mit `smpl`, `inst`. Der Leser nimmt `fmt`, `fact`, `data` und überspringt den Rest.
- IMA-ADPCM: `data` ist immer ein Vielfaches der Blockgröße, der letzte Block also aufgefüllt. `fact` nennt die echte Länge: 1.328 Einträge kürzer als die Blöcke, 17 gleich lang, 24 ohne `fact`. Der Dekoder schneidet auf `fact`.
- Gegenprobe: die ersten 40 IMA-ADPCM-Einträge dekodiert der eigene Dekoder bitgleich zum IMA-ADPCM-Codec von Windows (`imaadp32.acm` über msacm32, nur im Test). Dazu ein von Hand nachgerechneter Block.
- Zusammen 0,69 h PCM und 0,80 h IMA-ADPCM; längster Ton 2097 mit 35,3 s. Alle 3.194 entpacken in 1,1 s.
- Aufbau RIFF/WAVE nach "Multimedia Programming Interface and Data Specifications 1.0" (Microsoft, 1991), IMA-ADPCM nach der IMA-Empfehlung "Recommended Practices for Enhancing Digital Audio Compatibility in Multimedia Systems" (1992) und der Microsoft-Beschreibung von `WAVE_FORMAT_IMA_ADPCM` (Multimedia Standards Update 1994). Die Zählungen decken sich mit OpenSacred §10.2.

### MP3 in sound.pak (belegt)

- Alle 3.404: MPEG-1 Layer III, mono, 44.100 Hz, ohne ID3; Bitraten 48 kbit/s (2.546), 64 (766), 96 (20), 128 (72). Jeder Eintrag endet genau mit einem ganzen Rahmen. Zusammen 603.730 Rahmen = 15.771 s (4,4 h).
- 3.331 beginnen mit dem Sync-Wort `FF FB`.
- **73 beginnen mit Nullbytes**, und zwar genau so vielen, wie der erste Rahmen danach lang ist: 72-mal 417 Bytes vor einem 128-kbit/s-Rahmen, einmal 208 Bytes (Kennung 16.300) vor einem 64-kbit/s-Rahmen. Alle 72 Einträge mit 128 kbit/s gehören dazu. Kennungen: 16300, 16613-16622, 16648, 17013-17022, 17048, 17383-17392, 17418, 17550, 17763-17772, 17798, 17964, 18133-18142, 18167, 18523-18530, 18556, 19000, 19078, 19079, 19162, 19353, 20549.
- Warum (vermutet): ein ganzer erster Rahmen wurde mit Nullen überschrieben, vermutlich ein Infokopf des Kodierers (Xing/LAME-Rahmen hat die Länge eines normalen Rahmens). Dafür spricht, dass die Nullen immer genau eine Rahmenlänge haben und der Kodierer LAME Spuren hinterlassen hat (Zeichenfolge `LAME` im ersten echten Rahmen bei 34 der 73, `LAME3.92` in den Rahmen der 8 Platzhalter unten). Die Musikdateien zeigen dasselbe Muster (unten). Nicht vom Original belegt.
- Umgang: `find_first_mp3_frame` sucht den ersten gültigen MPEG-1-Layer-III-Kopf, hinter dem direkt ein weiterer Kopf gleicher Abtastrate und Kanalzahl folgt oder das Ende kommt, und alles davor wird ausgelassen. Ein Rahmen aus Nullen ist kein gültiger Rahmen und wäre ohnehin Stille. OpenSacred §10.2 beschreibt dasselbe Vorgehen ("the decoder must search for the sync word"), dort als Reparatur der Daten bezeichnet; laut OpenSacred §10.3 sucht auch der Decoder des Originals das Sync-Wort.
- **8 Einträge sind reine Stille** (neu, belegt): 17550, 17964, 19000, 19078, 19079, 19162, 19353, 20549 sind bytegleich (10.008 Bytes: 417 Nullbytes, dann 23 Rahmen mit 128 kbit/s, Hauptteil mit `LAME3.92` und `U`-Füllbytes) und dekodieren zu digitaler Stille. Vermutlich Platzhalter für nicht aufgenommene Sätze.
- Rahmenkopf und Rahmenlänge (`144 x Bitrate / Abtastrate + Auffüllbit`) nach ISO/IEC 11172-3.

### Musik unter mp3/ (belegt)

- 173 Dateien, 14.811 s (4,1 h); MPEG-1 Layer III 44.100 Hz; 137 x 256 kbit/s, 23 x 128, 8 x 160, 5 x 192 (davon 4 mono), sonst Joint Stereo.
- 19 beginnen mit dem Sync-Wort, 152 mit genau einem Rahmen voller Nullen (835, 417 oder 522 Bytes), 2 (`JINGLE_FIGHT_EASY14`, `JINGLE_FIGHT_EASY15`) mit einem Rest der vorigen Datei (1.347 und 1.859 Bytes, deckt sich mit OpenSacred §10.3). Dieselben zwei enden mit 793 und 1.305 Nullbytes nach dem letzten Rahmen. Umgang wie oben.
- openheilig `formats/install-inventory.md` ("Audio") und `pak-containers.md` nennen für `mp3/` und für `flags` 33 Ogg Vorbis. Das gilt für die untersuchte Linux-Fassung, nicht für GOG 2.28: hier ist keine Datei und kein Eintrag Ogg, alle sind MPEG-1 Layer III (belegt).
- Das Original spielt Musik als Miles-Strom (`AIL_open_stream` mit `.\MP3\<name>.mp3`, OpenSacred §10.3). Hier: `Mp3FileStream` liest die Datei in 32-KB-Stücken und dekodiert im Tonfaden, entpackt liegt nie mehr als ein Stück im Speicher.

### Musik-Kennungen (belegt)

Profile und Skripte nennen Musik mit Ton-Kennungen, die nicht in `sound.pak` liegen. Die Namenstabelle der GOG-Exe (VA `0x964870`, Dateistelle `0x564870`, 6.869 Einträge `{u32 Kennung; char Name[64]}`, beschrieben in OpenSacred §10.2) wurde dafür einmal gelesen: 171 der 173 Dateien heißen `SOUND_FX_<Dateiname>`, alle Kennungen 6500 bis 6717; `ATMOSPOT_WATERFALL.mp3` und `ATMO_VILLAGE_SIEGE_MILITARY.mp3` haben keine. `music_table.cpp` enthält nur diese 171 Paare Kennung/Dateiname (Daten, kein Code). Profil 10 `atmospot_waterfall` nennt 6507 = `ATMO_VILLAGE_SIEGE_MILITARY_SUMMER`, nicht die gleichnamige Datei (deckt sich mit openheilig "Audio").

### sndProfiles.pak (belegt)

| Stelle | Inhalt |
|---|---|
| Container | `SPF` Version 1, 8.192 Plätze; alle Verzeichniseinträge `flags` 35, `size` 184, Datensätze der Reihe nach hinter dem Verzeichnis; Datei = 0x100 + 8.192 x (12 + 184) Bytes |
| `0x00` | `char[32]` Name, Latin-1 (z. B. "gehirnfüssler" mit Byte 0xFC), leer = unbelegt (dann ist der ganze Datensatz null) |
| `0x20` | `u32` 1 bei allen 175 belegten |
| `0x24` | `u16[10]` immer 0 |
| `0x38` | `u16[8][8]` Gruppe x Platz: Ton-Kennung, 0 = leer |

- 175 Profile, 2.355 verschiedene Kennungen von 100 bis 21.613: 2.253 in `sound.pak` (alle WAV, kein MP3), 88 Musik (alle als Datei vorhanden), 14 fehlen ganz (11.189 bis 11.202, `THIEF_FLEE01-08` und `THIEF_FOLLOW01-06` aus `soldier_snd`; das Original überspringt sie vermutlich still, OpenSacred §10.2).
- Eine Gruppe ist leer oder ganz voll. Die Varianten wiederholen sich der Reihe nach bis Platz 8 (3 Varianten: `a b c a b c a b`). Einzige Ausnahme: `zombie02_snd` (2017) Gruppe 1 = `11025 11025 11026 11027 11028 11025 11025 11026` (neu, belegt).
- Auswahl: Platz `rand() & 7` (OpenSacred `docs/re/sound.md` "The fight's sounds", Funktion `0x4261D0`); durch das Auffüllen kommen frühe Varianten etwas häufiger. `SoundProfile::pick` macht dasselbe.
- Gruppennamen je Profilart (OpenSacred `docs/re/sound.md` "Profile groups", openheilig "Audio", Tabelle der Exe bei VA `0x9D6908`): Kreaturen `APPROACH ATTACK NORMALHIT CRITICALHIT FOLLOW FOLLOW_HEROFLEE FLEE DEATH`, Waffen `MISS HIT PARADE SHOOT DROP WOOSH`, Schritte `ENVIRONMENT FOOTSTEP_GRASS _WATER _SNOW _SWAMP _STONE _SAND _WOOD`, Objekte `USE OPEN KNOCK CLOSE`, Musik `PEACE NEARBY FIGHT JINGLE_DANGER JINGLE_FIGHT_NORMAL _HARD _OVER _EASY`, allgemein `SOUND00-07`.
- Welche Art ein Profil hat, steht nicht in der Datei. `profile_kind` leitet sie aus dem Platz ab (vermutet, nach der Platzvergabe in OpenSacred §10.1 und den Namen): 1, 2 Musik; 102 bis 114 Schritte; 500 bis 599 Waffen; 600 bis 699 Objekte; ab 1000 Kreaturen (auch die Heldenstimmen 1000 bis 1016, deren Gruppen 1 bis 3 belegt sind); Rest allgemein.
- Profil 1 `music` (belegt): `PEACE` und `NEARBY` = `MUSIC_WOOD01-03`, `FIGHT` = `MUSIC_FIGHT01-04`, `JINGLE_DANGER01-08`, `JINGLE_FIGHT_NORMAL01-08`, `_HARD01-08`, `_OVER01-08`, `_EASY01-08` (deckt sich mit OpenSacred §10.3).

## Mischer und Ausgabe

- Ausgabe 44.100 Hz 16 Bit Stereo: Rate aller MP3, von 1.807 der 1.825 PCM und 1.365 der 1.369 IMA-ADPCM (belegt), und laut OpenSacred `docs/re/sound.md` ("From the manager's level to the sound card", "seen") die Rate des Miles-Treibers im Original. Andere Raten werden linear umgerechnet.
- 32 Stimmen (Miles im Original: 28 Kanäle, ebd.). Lautstärke und Panorama linear (Mitte spielt beide Seiten voll), Summe als Gleitkomma, Begrenzung auf 16 Bit, Spitzenpegel für Anzeigen.
- `miles_gains(v, pan)` gibt die Pegelkurve des Originals: links `v^(5/3) * (1 - pan)^0.3`, rechts `v^(5/3) * pan^0.3`, in der Mitte bei `v = 1` je 0,8122 (OpenSacred `docs/re/sound.md` "Miles' law", aus `mss32.dll` 6.6g gelesen). Der Mischer nutzt sie nicht von sich aus; die Spiellogik setzt sie mit `set_gains`, wenn sie die Pegel des Originals treffen will.
- `AudioDevice` wie re-gruntz: `DirectSoundCreate8`, `DSSCL_PRIORITY`, primärer Puffer auf 44.100 Hz 16 Bit Stereo, sekundärer Ringpuffer 500 ms mit `DSBCAPS_GLOBALFOCUS | DSBCAPS_GETCURRENTPOSITION2`, Faden (`_beginthreadex`, `THREAD_PRIORITY_ABOVE_NORMAL`) füllt alle 10 ms bis 100 ms vor den Abspielzeiger, `DSERR_BUFFERLOST` mit `Restore`. Ohne Gerät oder nach einem Fehler mischt der Faden im Takt der Leistungsuhr in einen Wegwerfpuffer.
- MP3 über ACM: `acmStreamOpen` von `MPEGLAYER3WAVEFORMAT` (`MPEGLAYER3_ID_MPEG`, `nBlockAlign` 1, `nBlockSize` = Rahmenlänge ohne Auffüllbit, ein Rahmen je Block) nach PCM 16 Bit gleicher Rate und Kanalzahl, `ACM_STREAMOPENF_NONREALTIME`, Konvertierung in Stücken bis 23 KB, am Ende `ACM_STREAMCONVERTF_END`. Ob ein Codec da ist, prüft `acm_mp3_available` einmal mit `ACM_STREAMOPENF_QUERY`.

## Prüfung

`uv run --no-project python -I tools/build.py` baut mit `/W4 /WX` ohne Warnung, `sacred_test` besteht (alle Fälle, auch `assets_*` und `core_*`). `tests/test_audio.cpp` hat 7 Fälle mit 51 Prüfungen gegen die echten Daten:

- `audio_sound_pak_entries`: 50.000 Plätze, alle 6.598 erkannt (3.194 WAV, 3.404 MP3, keine andere Kennung, unbelegte ganz null), Kennungen 2 bis 21.616, Daten lückenlos; MP3: 3.331 direkt, 73 mit Nullbytes von genau einer Rahmenlänge, alle mono 44.100 Hz, enden mit ganzem Rahmen, Bitraten 2.546/766/20/72, 15.771 s.
- `audio_wav_all`: alle 3.194 WAV dekodiert, 1.825 PCM / 1.369 IMA-ADPCM, Formatzählung wie oben, Länge = `fact` bzw. Daten, Abtastrate 11.025 bis 44.100 Hz, Länge 0,005 bis 600 s; 40 IMA-ADPCM-Einträge bitgleich zum Windows-Codec. Dauer 1,1 s.
- `audio_ima_block`: Block von Hand nachgerechnet (`0, 11, 41, -22, -13`), kaputte WAV abgelehnt.
- `audio_mp3_acm`: Stichprobe aus jedem 50. MP3 und allen 73 mit Nullbytes (139 Einträge, 549 s Ton in 0,57 s) über ACM: alle mono 44.100 Hz, Länge jeweils genau Rahmen x 1.152, still nur die 8 Platzhalter. Ohne Codec meldet der Fall "übersprungen" und besteht.
- `audio_music_files`: alle 173 Dateien (erster Rahmen, Rahmenkette, Vorspann wie oben), 171 in der Musiktabelle und jede Kennung mit Datei; `MUSIC_WOOD01`, `JINGLE_FIGHT_EASY14`, `ATMO_WOOD` als Strom (2 s, stereo, hörbar, nach dem Zurückspulen gleich), `JINGLE_DANGER01` ganz gestreamt = 275 Rahmen x 1.152.
- `audio_profiles`: Rohaufbau aller 8.192 Datensätze, 175 Profile, 2.355 Kennungen, 2.253 in `sound.pak` (WAV), 88 Musik, 14 fehlende genau 11.189 bis 11.202, Gruppen voll oder leer und regelmäßig (bis auf `zombie02_snd`), `music` und `footsteps_hero_male` mit Namen und `pick`.
- `audio_mixer`: bekannte Eingaben gegen erwartete Ausgabe (exakt): mono auf beide Seiten und Ende, Summe zweier Töne, Panorama und Lautstärke, 22.050 auf 44.100 Hz, Schleife nahtlos, `stop`, Begrenzung mit Zählung, Gesamtlautstärke, Spitzenpegel, 32 Stimmen mit Verdrängung, Strom ohne und mit Schleife (Stücke zu 441), `miles_gains`; echter Ton 1020 unverändert durch den Mischer; `AudioDevice` ohne Gerät lässt einen 0,1-s-Ton nach der Uhr enden.

Gerätepfad auf dem Entwicklungsrechner (Windows 11, 05.12.2026): `sacred.exe -preview audio -sound 1020 -quit 3`, `-music MUSIC_WOOD01 -quit 5` und `-profile 2031 -quit 6` öffnen DirectSound mit 44.100 Hz, Log `Ton: 2.8 s ausgegeben, 0 Aussetzer` (bzw. 4,9 s und 5,9 s, je 0 Aussetzer); der MP3-Codec von Windows 11 wird gefunden. Bilder `m11-ton-pegel.png`, `m11-ton-musik.png`, `m11-ton-profil.png` unter dem Bilderordner. Angehört wurde nichts.

`dumpbin /imports` (VS 2022): neu sind nur `DSOUND.dll` (Ordinal 11 = `DirectSoundCreate8`) und `MSACM32.dll` (`acmStreamOpen`, `acmStreamClose`, `acmStreamSize`, `acmStreamPrepareHeader`, `acmStreamConvert`, `acmStreamUnprepareHeader`), dazu aus `KERNEL32.dll` `CreateEventA`, `SetEvent`, `WaitForSingleObject`, `SetThreadPriority`, `InitializeCriticalSection` und Verwandte. Alles gibt es auf XP SP3, keine API ab Vista.

## Gebietsmusik (Karte 3478)

An der GOG-Exe 2.28 mit capstone gelesen (07.12.2026), Daten gegen `World/sectors.keyx`. Wo nach den Adressen zu suchen war, kam aus OpenSacred `docs/re/sound.md`. Gehört hat die Engine noch niemand, und das Orakel nimmt keinen Ton auf.

### Quelle

- Jeder Sektor nennt seine Musik: `sectors.keyx +0x2D8`, eine Musik-Kennung. 4.158 der 6.050 Sektoren haben eine, 24 verschiedene Stücke; ein Sektor (47,63) trägt `0xFFFFFFFF`. Der Startsektor 50,39 hat 6560 (`MUSIC_WOOD01`) und die Natur `0x40` (`+0x1D8`). Test `timeline_sector_music_data`.
- Das Weltbild (`0x6263B0`) meldet Musik, Natur und Gebiet des Sektors an den Tonmanager (`0x67A7A0`, Ereignis 2), und nur, wenn die Musik nicht 0 ist (`0x626915`). Ein Sektor ohne Musik lässt also den letzten Stand. Gemeldet wird nur beim Sektorwechsel: `0x62A5C0` merkt sich den vorigen Sektor (`0x62A5EF`) und ruft die Meldung nur, wenn der neue ein anderer ist (`0x62AC15`); dazu kommt ein Aufruf beim Lesen eines Spielstands (`0x628C8E` in `0x6288F0`). Maßgeblich ist der Sektor des Bildausschnitts, die Engine nimmt den des Helden.
- Tonprofil 1 (`music`, `sndProfiles.pak`) ist nicht die Grundmusik. Seine Gruppe `PEACE` spielt `0x697710` nur nach einem Kampf, wenn kein Gebiet eine Musik gesetzt hat.

### Ablauf

- Ein Streampaar trägt Atmosphäre und Gebietsmusik (`cMSS::playMusic`, `0x694510`). Beide klingen nur in der Blende gleichzeitig. Phase `+0x698`: 2 Atmosphäre, 3 Musik.
- Der Tonmanager wird je Spiel zurückgesetzt (`0x676E00`, vom Aufbau der Engine bei `0x60AC5A` und beim Laden bei `0x61B89C`): Phase 2, Uhr 0. Neues Spiel und Laden beginnen also mit der Atmosphäre. `0x6822E5` würfelt `rand() & 1`, wenn die Phase 0 ist; Phase 0 setzen die Ereignisse (12,2) und (12,5), und ob eines davon nach dem Zurücksetzen noch kommt, ist nicht belegt (angenommen: nein).
- Wechsel nach 180 s (`0x8961F0`), die Uhr zählt nur außerhalb von Abend und Nacht (`0x69BCF6`, "Tageszeit"). Läuft gerade eine Blende, gehen 20 s ab (`0x896220`). Gelingt der Wechsel nicht (der Ort hat keine Atmosphäre), wird er im nächsten Bild wiederholt.
- Meldet das Weltbild einen anderen Sektor: in der Atmosphäre wird die Schleife neu gewählt, in der Musikphase auf die Musik des Sektors geblendet. Läuft gerade eine Blende, verfällt der Wechsel in der Musikphase (`0x6824E6` bis `0x68252B`), er wird nicht nachgeholt. Ein Stück eines Skripts ohne Steuerung bleibt aus demselben Grund bis zum nächsten Sektorwechsel oder Wechsel nach 180 s.
- Blende linear über 7 s: das neue Stück steigt je Bild um Ziel mal dt mal 2,857142925 mal 0,05, das alte fällt mit seinem Ziel (`0x69C5D6` bis `0x69C6A0`). Dasselbe Stück bleibt unberührt; wer gerade ausblendet, kommt ohne Neubeginn zurück (`0x69C8A6`).
- Ziel ist der Regler (Atmosphären `ATMO...`: Geräusche, sonst Musik; `0x69C572`) mal Faktor des Stücks (Tabelle, die `0x69AA80` füllt, `flow/area_music.cpp`; `MUSIC_WOOD01` 0,85).
- Atmosphäre zu Natur und Gebiet: `0x696A90`, Tagesspalte aus den Tabellen `0x696F50`/`0x696F38` (Natur) und `0x697058`/`0x697034` (Gebiet). Wald, Gras (`0x30` bis `0x50`) geben `ATMO_WOOD`.
- Friedhof (6504) und Arenen (6508, 6509): es bleibt bei der Atmosphäre, kein Wechsel (`0x682449` bis `0x6824CD`, `0x69BD48`, "Friedhof und Außenarena").
- Skripte: `PlayMusic` blendet auf demselben Streampaar, die Phase bleibt (`0x4ADD38`). `PlayJingle` spielt einmal darüber; in der Musikphase setzt es die Uhr auf 200 s, die Musik weicht (`0x6952FF`). `SetScriptSoundControle` 1 hält Sektorwechsel und Wechsel an, setzt in der Musikphase die Uhr auf 200 s und verfällt nach 300 s; 0 gibt den Strom an Gebiet bzw. Atmosphäre zurück (`0x6791C0`).

### Tageszeit (Karte 3712)

- Der Tonmanager führt die Tageszeit in `+0xA34` (Ereignisse (3,1) bis (3,4), `0x682572` bis `0x6825BB`): 0 Tag (320 < t < 1220 Minuten, `0x41BA60`), 1 Abend (1220 bis 1340, `0x41BB50`), 2 Nacht (t < 200 oder t > 1340, `0x41BAB0`), 3 Morgen (200 bis 320, `0x41BB00`).
- Abend und Nacht verlangen die Atmosphäre: in der Musikphase steht die Uhr sofort auf 200 s (`0x682580`, `0x682599`, `0x691310`), und sie zählt in beiden nicht (`0x69BCF6`). Der Morgen lässt sie wieder laufen.
- Die Schleife wählt `0x696A90` dann aus der Nachtspalte: erst die Natur (`0x696E54`/`0x696E40`, Verlies nimmt `ATMO_WOOD_NIGHT`), sonst das Gebiet (`0x697148`/`0x69712C`). Läuft beim Wechsel der Tageszeit schon eine Atmosphäre, bleibt sie bis zum nächsten Sektorwechsel.
- Die Engine nimmt dieselbe Minute wie die Weltfarbe, also auch `-daytime`.

### Friedhof und Außenarena

- Sektoren mit 6504 oder 6509 legen diese Schleife auf einen eigenen Strom über die Atmosphäre (`0x682449` bis `0x68249D`, `0x695400`), eingeblendet ab 0 mit demselben Schritt wie die Blende, am Regler der Geräusche (`0x69BF10` bis `0x69C148`). Ein Sektor mit anderer Musik blendet sie aus (`0x682486`), solange gilt die Atmosphäre (`0x6824BD`) und der Wechsel ruht (`0x69BD34`).
- Das Original öffnet den Strom bei jedem Sektorwechsel auf dem Friedhof neu; die Engine lässt ihn weiterlaufen (eigene Festlegung).

### Einmal-Strom und Tod

- `0x694FE0(Stück, gezwungen, an der Skriptsteuerung vorbei)` spielt einmal über allem, am Regler der Musik. Er weist ab: unter Skriptsteuerung ohne Durchlass, in der Innenarena, bei Musikregler 0, und ungezwungen auch, solange dort etwas klingt, Kampfmusik läuft oder der Friedensstrom in der Musikphase ist (`0x695258`, `0x6952C1`). Gezwungen beendet er die Kampfmusik und schickt die Musik in die Atmosphäre (`0x6952CE` bis `0x695318`).
- Tod des Helden: Kampfmusik beenden, in der Musikphase Uhr 200, `MUSIC_DEATH` gezwungen (`0x6853DD` bis `0x68541B`).

### Kampf

Die Wägung `0x68BEA0` läuft je Bild (`0x69BCCA`).

- Beteiligte Gegner (`0x68CB29` bis `0x68CBAA`): Champions und Bosse immer; sonst Feinde näher als 450, höchstens zwei Stufen unter dem Helden, die gehen (Anteil über 50 %), laufen (über 30 %) oder schlagen (über 20 %). Außer Kampf ist der Held ohne beteiligte Gegner und ohne Feind näher als 800 oder im Angriff (`0x678F80`).
- Erste Gegner nach mehr als 60 s Ruhe, in der Atmosphäre: einer `JINGLE_FIGHT_EASY` (Sperre 30 s), zwei oder drei `_NORMAL` (45 s), mehr `_HARD` (60 s) (`0x68CC73` bis `0x68CE06`). Jede Variante kommt aus Tonprofil 1 (01 bis 08) oder 2 (09 bis 16), je zur Hälfte.
- Einmal je Sekunde ohne Kampfmusik (`0x68CE1A` bis `0x68D56B`), nach Zahl n und Vorsprung m (mittlere Stufe bis 700 weniger die des Helden):

| n | m | was kommt |
|---|---|---|
| 1, 2 | -1 bis 1 | `JINGLE_DANGER` in Ruhe, sonst `_EASY` (Sperre 45 s), nur über der Atmosphäre |
| 1 bis 7 | über 10 | Prüfung der Überlegenheit (unten) |
| 3 bis 5 | bis 2 | Wurf: bei 4 oder 5 halb Kampfmusik Art 0, sonst `_NORMAL` (60 s) |
| 3 bis 5 | 2 bis 10 | halb Kampfmusik Art 1, sonst `_NORMAL` |
| 6, 7 | bis 10 | halb Kampfmusik Art 1, sonst `_HARD` (60 s), in der Musikphase Art 2 |
| ab 8 | jedes | Kampfmusik Art 2 |

- Steht in der Musikphase ein Jingle an, würde ihn der Einmal-Strom abweisen: die Musik weicht (Uhr 200), die Sperre steht auf 4 bis 5 s, und alle 10 s wird gefragt, ob der Kampf vorbei ist; dann kommt die Musik zurück (`0x68CBF6`, `0x68D02F`, `0x68D294`).
- Dazu bei Feinden ab vier Stufen über dem Helden (`0x68CE5B` bis `0x68D0D5`): stehende oder gehende bringen in der Atmosphäre `_DANGER`, laufende oder schlagende `_HARD`; ist die Ruhe durch einen Treffer weg (Ereignis (1,2), `0x68225A`), kommt bei einem näher als 500 und mehr als fünf Stufen darüber Kampfmusik Art 2.
- Überlegenheit (`0x68D497` bis `0x68D54F`): liegt m über 10 plus 5 je Schwierigkeit, `MUSIC_WRONGLEVEL` per Blende, sonst Kampfmusik Art 2. Dass `0x182EE44` bei 0 mit Bronze beginnt, ist vermutet.
- Kampfmusik (`0x695E70`): setzt hart in voller Lautstärke ein. Wüste `MUSIC_FIGHT05` bis `10`, Nuk-Nuk und Karibik ihr eigenes Stück, sonst nach Art und `rand() % 9` (Tabelle `0x9DF15C`): Art 0 `01`/`05`, 1 `04`/`06`, 2 `02`/`03`. Solange sie läuft, ruht der Wechsel (`+0xAF28`), und ein Sektorwechsel merkt sich nur den Ort (`0x6822A2`).
- Ende (`0x697710`), sobald der Held außer Kampf ist: tagsüber in der Musikphase Blende zur Gebietsmusik, sonst zur Atmosphäre; 10 s Sperre für die nächste. Stand die Uhr über 180 s, geht sie auf 120 (`0x679018`).
- Die Exe fordert dabei `JINGLE_FIGHT_OVER` an, er erklingt aber nie: die Marke der Kampfmusik (`+0xAF4A`) fällt erst danach (`0x69780F`), und der Einmal-Strom weist so lange ab (`0x6952C1`). Die Engine spielt ihn darum nicht (OpenSacred `docs/re/sound.md` nennt ihn).

Die Engine erhebt die Kampflage aus dem Zustand des Augenblicks (`flow::survey_foes`): Kampfphase und Gang statt der Anteile über 16 Takte, Abstände in Bildpunkten bei Zoom 1, Stufen nur von Kreaturen, die eine haben (vermutet gleichwertig, nicht am laufenden Original verglichen). Gewürfelt wird mit eigenem Zufall, damit der Kampf seine Folge behält.

### In der Engine

`flow::Soundtrack::update(dt, Sektor des Helden, Tageszeit und Kampflage)` je Spielbild, mit dem dt der Logik; ohne Gerät und im Zeitraffer läuft der Zustand weiter, nach dem Zeitraffer beginnt das Stück ohne Blende. Das Log nennt jeden Wechsel (`Musik: ATMO_WOOD (Gebiet 6560, Natur 0x40)`). Im Esc-Menü steht der Zustand (das Original hat dafür ein eigenes Ereignis (12,1); wann es kommt, ist nicht belegt). Tests `timeline_*` und `combat_music_survey`.

### Live volume controls

- Sample playback (0x693510) uses the effects level at +0x78. Speech (0x693FE0) can override that gain with +0x74. The voice setter (0x677FB0) also updates the current line. The engine routes dialogue, hero introductions, battle cries and creature voice profiles to speech. Other samples, rain, spell loops and ATMO streams use effects. The original also checks a name in the speech path. The engine classifies by source instead.
- Startup reads voice and effects in units of 1/128 (0x81ADD6, 0x81AFB6). The original previews slider fractions (0x716E00). This engine uses the startup scale throughout, with music in percent. Running samples keep their distance gain and pan. The sliders act on both sides of a fade and on jingles.
- Mute (0x6902F0) stops samples and pauses streams in the original. Here sound off stops samples, rejects new ones and silences streams while their clocks continue. Movies start without device audio.
- On a timed turn with music below 0.001, ambience continues while the phase and timer advance (0x69BDBE). Sector changes (0x68251D) and script release (0x6791C0) still request area music in the music phase. At 0x69C624 the outgoing fade can borrow the incoming step. We track fade progress independently of gain and close the outgoing stream when both targets are zero.
- Checks: `timeline_sound_levels`, `timeline_music_off_keeps_ambience`, `timeline_fade_out_with_slider_zero`, `ui_options_sound_preview`.

### Offen

- Fanfaren am Ende einer Nebenquest (`JINGLE_FANFARE01`/`02`, Ereignis (9, `0x42`); die Musik sackt dabei kurz ab).
- Kneipe und belagerte Dörfer (`MUSIC_PUB`, die Questvariablen `RegionChange` und `Globalchange1`).
- Die Innenarena (6508): `MUSIC_DUNGEON04` auf dem eigenen Strom, der Friedensstrom blendet aus (`0x682457`); das Sonderstück `MUSIC_ARENA01` der Außenarena (`0x695093`).
- Wasserfälle.
- Die gemerkten Stellen der Stücke (das Original setzt ein in Ruhe verlassenes Stück beim Einblenden dort fort, nach OpenSacred `0x69498E` und `0x694F28`, nicht selbst gelesen); Stücke beginnen hier von vorn.

## Prüfansicht

`sacred.exe -preview audio [-sound <nummer>] [-music <datei>] [-profile <nummer>]`

- Töne (Vorgabe): Pfeil links/rechts blättert durch die belegten Kennungen, auf/ab springt um 100, Leertaste spielt erneut. Unten die Lage in der Liste und die Art (blau WAV, orange MP3).
- `-profile`: Pfeil links/rechts wechselt das Profil, 1 bis 8 spielt eine Variante der Gruppe (`rand() & 7`), Leertaste alle belegten Gruppen nacheinander (am Anfang automatisch). Unten die 8 Gruppen mit der Zahl ihrer Varianten, die spielende leuchtet.
- `-music`: Datei aus `mp3/` (mit oder ohne `.mp3`) gestreamt in Schleife, Pfeil links/rechts wechselt das Stück der Musiktabelle.
- Links Pegel links/rechts als Balken, daneben der Pegelverlauf, im Fenstertitel was gerade spielt (auch im Log).

## Offene Punkte

- **Hörprobe steht aus**: auf dem Entwicklungsrechner lief die Ausgabe ohne Aussetzer, gehört hat niemand. Ebenso der Lauf auf dem XP-Testrechner: ob dort der MP3-Codec (`l3codeca.acm`, kommt auf XP mit dem Windows Media Player) gefunden wird, ist vermutet, nicht geprüft.
- Verzögerung des MP3-Dekoders: der Codec von Windows 11 liefert genau Rahmen x 1.152 Zeitpunkte. Ob darin Stille der Dekoderverzögerung (529 Werte) am Anfang steckt und ob Miles sie abschneidet, ist nicht verglichen; bei Musikschleifen kann eine kurze Lücke an der Nahtstelle entstehen.
- Von der Musik des Originals fehlen die im Abschnitt "Gebietsmusik" genannten Teile. Die Pegelkurve (`miles_gains`) und der Raumklang fehlen.
- Art der Profile 1000 bis 1016 (Heldenstimmen): welcher Gruppensatz gilt, ist nicht belegt (hier: Kreaturen).
- Musikstrom liest im Tonfaden von der Platte (32 KB je rund 1 s bei 256 kbit/s). Auf langsamen Platten kann das Aussetzer geben; dann ein Vorlesefaden.
- Raumklang (Pegel nach Abstand und Lage zur Kamera, OpenSacred "A sound's place") macht die Spiellogik mit `set_gains`.

## Integration

- Geänderte bestehende Datei: nur `engine/CMakeLists.txt`, am Ende eine Zeile mit Kommentar: `target_link_libraries(sacred_engine PUBLIC dsound msacm32)`. `dxguid` ist nicht nötig (`DirectSoundCreate8` liefert `IDirectSound8` direkt).
- Neu: `engine/audio/*`, `app/preview_audio.cpp` (registriert sich mit `SACRED_PREVIEW`), `tests/test_audio.cpp`, diese Datei. `app/main.cpp`, `app/CMakeLists.txt`, `tests/CMakeLists.txt` sind unverändert (Glob).
- `docs/xp-build.md` nicht angefasst; beim Zusammenführen dort nachtragen: Meilenstein 11 unter "Stand", `engine/audio/` in der Tabelle "Aufbau", und in "Technik/Ton" die 73 Nullbyte-Einträge (genau eine Rahmenlänge, werden übersprungen), die 8 stillen Platzhalter und die Musik (173 MP3, gestreamt).
- Für das Spiel: `SoundBank` einmal nach dem Vfs anlegen, `AudioDevice` nach dem Fenster (Fenstergriff für `SetCooperativeLevel`). Schritte über das Schrittprofil der Figur (`footsteps_*`, Gruppe nach Bodenart), Waffen über 500 bis 516, Kreaturen über ihr Profil (Gruppe nach Ereignis), Musik nach dem Sektor (`flow/soundtrack.h`, Abschnitt "Gebietsmusik"; Profile 1 und 2 liefern die Kampfjingles, nicht die Grundmusik).
- `SoundPak` und `SoundBank` brauchen keine Fenster und lassen sich in Tests ohne Gerät benutzen; `AudioDevice(nullptr, 44100, true)` öffnet gar kein Gerät.
