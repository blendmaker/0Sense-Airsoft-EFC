# Anleitung: EFC-Programmiermodus & Signaltöne (Deutsch)

## 1. Programmiermodus starten & bedienen
1. **Waffe entladen, sichern und Akku abziehen.**
2. **Einige Sekunden warten (ca. 3–5 s):** Nach dem Trennen des Akkus hält der Pufferkondensator auf dem Board den Mikrocontroller noch für ein paar Sekunden unter Spannung. Wird der Akku zu schnell wieder angesteckt, startet die EFC im normalen Betriebsmodus statt im Programmiermodus.
3. **Abzug gedrückt halten** und währenddessen den **Akku anstecken**.
4. Den Abzug halten (ca. 2 Sekunden), bis **2 lange Signaltöne** über den Motor den Start des Programmiermodus bestätigen, danach den Abzug loslassen.
5. **Untermenü wählen:** Die EFC spielt nacheinander kurze Töne für die drei Untermenüs ab (**1×**, **2×** oder **3×** kurzer Ton). Um ein Menü zu öffnen, den Abzug unmittelbar nach der entsprechenden Tonfolge für **ca. 0,5 Sekunden gedrückt halten**.
6. **Option wählen & speichern:** Im gewählten Untermenü zählt die EFC die verfügbaren Optionen ebenfalls mit kurzen Tönen durch. Unmittelbar nach der gewünschten Anzahl kurzer Töne den Abzug wieder **ca. 0,5 Sekunden gedrückt halten**. Die Auswahl wird gespeichert und der Programmiermodus wird automatisch mit **2 langen Signaltönen** verlassen.

---

## 2. Die 3 Untermenüs im Detail

### Menü 1 (1× kurzer Ton): Sensitivität – 10 Optionen
Stellt die Empfindlichkeit der sensorlosen Zykluserkennung von **Stufe 1 (wenig sensibel)** bis **Stufe 10 (höchst sensibel)** ein:
* **Motor kappt zu früh** (der Motor stoppt bereits beim Aufziehen der Feder, bevor ein Schuss fällt):
  $\rightarrow$ **Sensitivität reduzieren** (niedrigeren Wert wählen).
* **AEG überdreht** (der Piston bleibt zu weit hinten stehen oder es lösen sich im Semi-Modus Doppelschüsse):
  $\rightarrow$ **Sensitivität erhöhen** (höheren Wert wählen).

### Menü 2 (2× kurzer Ton): Feuerwahl – 4 Optionen
* **1× kurzer Ton:** Semi
* **2× kurzer Ton:** Binary (Schuss beim Ziehen und Loslassen des Abzugs)
* **3× kurzer Ton:** 3-Round Burst (3er-Salve)
* **4× kurzer Ton:** Auto (Vollautomatik)

### Menü 3 (3× kurzer Ton): Precocking – 5 Optionen
* **1× bis 5× kurzer Ton:** Vorspannung des Pistons in 5 Stufen von **0 % bis 40 %** (Stufe 1 = 0 % / aus, Stufe 5 = 40 %).

---

## 3. Signaltöne im Überblick
* **Normaler Start (Akku anstecken ohne gedrückten Abzug):** Kein Ton.
* **2× langer Ton:** Eintritt in den Programmiermodus sowie Verlassen des Programmiermodus nach dem Speichern einer Option.
* **1× bis 3× kurzer Ton (Hauptmenü):** Zeigt das jeweilige Untermenü an.
* **1× bis 10× kurzer Ton (Untermenü):** Zeigt die jeweilige Option/Stufe innerhalb des Menüs an.

