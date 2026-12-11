# Mateo Choir – VST3 (Windows 64-bit)

Wtyczka, która z jednego wokalu robi chórek do 5 śpiewaków: harmonie zgodne z akordami, sekcje utworu, humanizacja i pogłos. Działa w czasie rzeczywistym w DAW. Ma standardowy wygląd Mateo: czerwony panel, drewniana obudowa, okrągłe logo **M** i pokrętła 3D.

![Mixer](docs/mixer.png)
![Editor](docs/editor.png)

## Funkcje

| Moduł | Co robi |
|---|---|
| **5 kart śpiewaków** | twarz, wybór śpiewaka, partia, **CHARACTER** (barwa: ciemniej/jaśniej), **VOLUME**, **PAN**, dioda ON/OFF, **S** (solo), miernik |
| **10 śpiewaków** | Ola (sopran), Zuza (mezzo), Kasia (alt), Marta (sopran), Ewa (mezzo), Tomek (tenor), Kuba (baryton), Bartek (tenor), Piotr (bas), Adam (baryton). Każdy ma własną barwę, vibrato i nawyk rytmiczny |
| **Partie** | Lead (jak oryginał), Unison (dubel czysto w skali), Harmony +1/+2/+3 (nad melodią), −1/−2/−3 (pod melodią), Octave +/− |
| **SOURCE** | głośność oryginalnego wokalu, ON/OFF (OFF = sam chór), solo |
| **CHOIR** | głośność całego chóru + mierniki L/P |
| **Sekcje A–H** | 8 sekcji (Verse, Pre-Chorus, Chorus…). Każda ma własnych śpiewaków, partie, akordy, Timing/Variation/Detune/Reverb. Przełączasz je kliknięciem albo automatyką parametru **Section** w DAW. Prawy klik: zmiana nazwy, kopiowanie, reset |
| **HARMONY ENGINE** | **KEY**, **SCALE** (7 skal), **CHORDS FROM**: Chord Lane / MIDI In / Key Only, **HARMONIZE** (CHORD ↔ MELODY), **SMOOTH** (płynność przejść), **DETECT KEY** (rozpoznaje tonację z wokalu) |
| **Chord Lane** (widok EDITOR) | 1–16 taktów akordów na sekcję, od wybranego taktu DAW, zsynchronizowane z tempem i pozycją projektu |
| **ENSEMBLE** | **TIMING** (5 pozycji: Ahead … Behind), **VARIATION** (mikro-przesunięcia na każdej nucie), **DETUNE** (Off/Low/Medium/High), **REVERB** |
| **PERFORMANCE** | **VIBRATO**, **LIFE** (auto-character: barwa i głośność każdego śpiewaka delikatnie „żyją”), **WIDTH** (szerokość stereo) |
| **EDITOR** | edytor nut jak w Melodyne: nuty („klocki”) 5 głosów i głównego wokalu na osi czasu projektu, do przesuwania, strojenia i cięcia (opis niżej) |
| **MIDI** | w trybie MIDI In zagrane akordy ustawiają harmonię (zostają do następnego akordu) |
| **Inne** | skalowanie okna 60–160%, podpowiedzi po najechaniu, bypass z kompensacją opóźnienia, pełny zapis w projekcie |

## Czym różni się od ReSing Choir

- ReSing Choir to samodzielna aplikacja z modelami AI prawdziwych śpiewaków, które renderuje offline. **Mateo Choir to wtyczka VST3 działająca na żywo.** Głosy powstają z Twojego własnego wokalu (zmiana wysokości z zachowaniem formantów + barwa śpiewaka), więc nie zabrzmią jak zupełnie inna osoba tak przekonująco jak modele AI.
- Najlepiej działa na czystym, suchym, jednogłosowym wokalu (bez pogłosu i dubli).
- Żeby edytować nuty, wokal trzeba raz przetransferować (TRANSFER + odtworzenie utworu), tak jak w Melodyne użytym jako zwykła wtyczka. Wersji z ARA (bez transferu) na razie nie ma.
- Opóźnienie to ok. 100 ms. DAW kompensuje je automatycznie, ale wtyczka jest do miksu, nie do odsłuchu podczas nagrywania.

## Edycja nut i strojenie (EDITOR, działa jak Melodyne)

1. Wstaw Mateo Choir na ścieżkę z wokalem i ustaw kursor przed początkiem wokalu.
2. W widoku **EDITOR** kliknij **TRANSFER** (zacznie migać), puść utwór w DAW i zatrzymaj, kiedy wokal się skończy. Przycisk sam się wyłączy.
3. Po krótkiej analizie każdy głos i **LEAD VOCAL** (Twój wokal) mają nuty. Kliknij ścieżkę na liście po lewej albo nutę w edytorze, żeby ją edytować.
4. Narzędzia:
   - **MAIN**: przeciąganie w górę i w dół (po siatce), w lewo i w prawo, rozciąganie końcówek. Dwuklik stawia nutę na siatce.
   - **PITCH**: dostrajanie w centach (Shift = po siatce). Dwuklik ustawia nutę równo na półtonie.
   - **MOD**: ilość vibrato (0–200%). Dwuklik przełącza 0 / 100%.
   - **DRIFT**: pływanie dźwięku w nucie (0 = prosto). Dwuklik przełącza 0 / 100%.
   - **FORMANT**: barwa bez zmiany wysokości. **AMP**: głośność nuty, dwuklik wycisza nutę.
   - **SPLIT**: kliknięcie tnie nutę na dwie.
5. **Grid** (Scale / Chromatic / Off) i **Time** (Bar / Beat / 1/8 / 1/16) ustawiają siatkę. **CORRECT PITCH** to makro z dwoma suwakami (Pitch centre i Pitch drift) dla zaznaczonych nut albo całej ścieżki.
6. Klawiatura: Delete wycisza, strzałki zmieniają o półton (Shift o oktawę, Alt o 10 centów), Ctrl+Z / Ctrl+Y cofają i ponawiają, Ctrl+A zaznacza wszystko. Prawy klik na nucie otwiera menu.
7. Przewijanie: kółko myszy przesuwa w górę i w dół, Shift + kółko w lewo i w prawo, Ctrl + kółko powiększa czas, Alt + kółko powiększa wysokość. **FOLLOW** przewija za kursorem DAW.
8. Nuty edytowane ręcznie zostają, gdy zmienisz tonację, akordy albo partie. Pozostałe nuty przeliczają się same. **RESET** przywraca nuty wygenerowane.
9. **PLAY EDITS** włączone: chór gra Twoje nuty. Wyłączone: chór śpiewa na żywo za wokalem, bez transferu.
10. **EXPORT** zapisuje każdy głos, nastrojony wokal i zmiks chóru do plików WAV (folder `Dokumenty\Mateo Choir\Exports`). Przyciskiem **DRAG** przeciągniesz je do DAW. Ustaw je na samym początku projektu (0:00).

Przetransferowany wokal jest zapisany w `%APPDATA%\Mateo\Mateo Choir\Takes`, a edycje w projekcie DAW. Nie kasuj tego folderu, jeśli chcesz wrócić do starych projektów.
Jeśli zmienisz wokal w DAW po transferze, zrób TRANSFER jeszcze raz.

## Budowanie przez GitHub (tak jak poprzednie wtyczki Mateo)

1. Załóż nowe repozytorium, np. **MateoChoir**.
2. Wgraj **wszystkie** pliki z tego folderu, razem z ukrytym folderem `.github`.
3. Wejdź w **Actions** → *Build Mateo Choir (Windows VST3)*. Uruchamia się samo po wgraniu, albo kliknij **Run workflow**.
4. Po zakończeniu (ok. 10–15 min) pobierz artefakt **MateoChoir-VST3-Windows-x64** i rozpakuj.
5. Skopiuj folder **`Mateo Choir.vst3`** do `C:\Program Files\Common Files\VST3\` i przeskanuj wtyczki w DAW.

## Twarze śpiewaków

- Przy budowaniu skrypt `scripts/download_faces.sh` pobiera 10 losowych twarzy wygenerowanych przez AI (to ludzie, którzy nie istnieją). Pobiera je z fakeface.rest, a gdy to nie zadziała, z thispersondoesnotexist.com. Twarze trafiają do środka wtyczki.
- We wtyczce: **kostka** na zdjęciu pobiera nową losową twarz, a **kliknięcie w zdjęcie** pozwala wczytać własne zdjęcie albo przywrócić oryginał. Zdjęcia zapisują się w `%APPDATA%\Mateo\Mateo Choir\Faces`.
- Jeśli jakiejś twarzy nie udało się pobrać przy budowaniu, wtyczka pobierze ją sama przy pierwszym otwarciu (potrzebny internet).
- Własne twarze na stałe: wrzuć do repo `Resources/faces/face_0.jpg … face_9.jpg` (0–4 to kobiety: Ola, Zuza, Kasia, Marta, Ewa; 5–9 to mężczyźni: Tomek, Kuba, Bartek, Piotr, Adam).

## Szybki start

1. Wstaw Mateo Choir na ścieżkę z wokalem. Na ścieżce stereo chór jest stereo, na monofonicznej wyjście jest mono.
2. Ustaw **KEY/SCALE** albo puść kawałek wokalu i kliknij **DETECT KEY**.
3. W widoku **EDITOR** kliknij takty w linii **CHORDS** i wybierz akordy. Możesz też ustawić *Chords from: MIDI In* i wysyłać akordy z ścieżki MIDI.
4. Wybierz śpiewaków i partie, a potem ustaw **HARMONIZE**: CHORD to głosy na dźwiękach akordu, MELODY to głosy równoległe do melodii.
5. Dla zwrotki i refrenu ustaw różne sekcje i automatyzuj parametr **Section**.

## Struktura projektu

- `Source/ChoirEngine.*`, `Source/PitchDetector.*` – DSP na żywo: detekcja wysokości (YIN), PSOLA z formantami, silnik harmonii, humanizacja, pogłos
- `Source/Take.*`, `Source/TakePlayer.*`, `Source/TakeManager.*` – transfer, analiza nut, edycja, odtwarzanie edytowanych nut, eksport, zapis
- `Source/NoteEditor.*`, `Source/Content.*` – edytor nut i główny układ okna
- `Source/PluginProcessor.*` – parametry, sekcje, MIDI, transport DAW, zapis stanu
- `Source/PluginEditor.*`, `Source/Components.*`, `Source/MateoLookAndFeel.*` – interfejs w stylu Mateo
- `Source/FaceStore.*` – zdjęcia śpiewaków (wbudowane, pobierane, własne)
- `tests/` – testy DSP i renderowanie zrzutów ekranu (`-DMATEO_BUILD_TESTS=ON`, niepotrzebne do wtyczki)
