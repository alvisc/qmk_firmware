# ck351

![ck351](imgur.com image replace me!)

*A short description of the keyboard/project*

* Keyboard Maintainer: [alsc](https://github.com/alsc)
* Hardware Supported: *The PCBs, controllers supported*
* Hardware Availability: *Links to where you can find this hardware*

Make example for this keyboard (after setting up your build environment):

    make ck351:default
    
    or
    
    qmk compile -kb ck351__ -km default

Flashing example for this keyboard:

    make ck351:default:flash
    
    or
    
    qmk flash -kb ck351 -km default
    

See the [build environment setup](https://docs.qmk.fm/#/getting_started_build_tools) and the [make instructions](https://docs.qmk.fm/#/getting_started_make_guide) for more information. Brand new to QMK? Start with our [Complete Newbs Guide](https://docs.qmk.fm/#/newbs).

## Bootloader

From QMK, enter LDROM through the Raw HID `bootloader` command or by holding
Fn + right Ctrl + right Shift + Pause. Bootmagic is disabled in this build.

By default, the CK351-specific `bootloader_jump()` only selects LDROM temporarily
and requests a system reset; it does not read or write flash configuration.
To opt into the configuration update, add `#define CK351_BOOT_CONFIG_WRITE` to
the keyboard's `config.h`, or `OPT_DEFS += -DCK351_BOOT_CONFIG_WRITE` to `rules.mk`.
The following configuration-update behavior applies only with that define enabled.

The function first reads CONFIG0 and checks whether its target bits already match.
Only when CONFIG0 needs changing does it read CONFIG1 and proceed to erase/program.
It sets CONFIG0 CBS[7:6] to `11` (persistent APROM boot without IAP) and sets
CONFIG0 bit 1, preserving all other CONFIG0 bits and the existing CONFIG1 value.
For example, CONFIG0 `0xF78FFB7D` becomes `0xF78FFBFF`. If CONFIG0 already has
the desired bits, no erase/program operation is performed.

When a change is needed, the configuration page is erased and both words are
programmed and checked by readback. Interrupts are disabled during the operation.
On a detected FMC error or timeout, the function returns without resetting.
On success, it selects LDROM temporarily through `FMC_ISPCTL.BS` and requests a
system reset. After power cycling, the persistent selection starts APROM again.
This applies to both the Raw HID bootloader command and the Fn bootloader chord.
The default keymap chord is Fn + right Ctrl + right Shift + Pause, with no hold
delay. Hold Fn first, then the three chord keys. Those chord keys are consumed
in the Fn layer; Fn + R remains a normal R keypress.

This operation changes flash configuration, not the external QMK EEPROM. Keep
power connected throughout erase/programming: a power loss or programming error
after erase can leave CONFIG0/CONFIG1 incomplete. A failed operation is not rolled
back automatically. This APROM-side implementation does not use the LDROM ISP
command `0xA1` or its software guard for CONFIG0 bit 1.

## Wechsel von Originalfirmware zu QMK

### Bootauswahl und Voraussetzungen

APROM enthält die Anwendungsfirmware, LDROM den Nuvoton-ISP-Bootloader.
Beim hier untersuchten Wechsel in LDROM schreibt die Originalfirmware CONFIG0
und stellt die Bootauswahl **dauerhaft auf LDROM**. Das Flashen von QMK in APROM
ändert diese Auswahl nicht automatisch.

Der hier beschriebene Flashvorgang mit dem Nuvoton ISP Tool schreibt nur die
QMK-Anwendung in APROM, **keine CONFIG-Werte**. CONFIG-Programmierung im Tool
darf dafür nicht zusätzlich ausgewählt werden. LDROM erhalten und nicht durch
ein Anwendungsimage überschreiben. Der ISP kann QMK anschließend temporär
starten; die permanente APROM-Auswahl stellt dann die laufende QMK-Firmware her.

Für diese Umstellung muss QMK mit aktiviertem `CK351_BOOT_CONFIG_WRITE` gebaut
werden. In der Keyboard-Konfiguration steht dafür:

```makefile
CK351_BOOT_CONFIG_WRITE = yes

ifeq ($(CK351_BOOT_CONFIG_WRITE),yes)
OPT_DEFS += -DCK351_BOOT_CONFIG_WRITE
endif
```

Die Make-Variable allein genügt nicht: Der `ifeq`-Block erzeugt das C-Define.
Ohne dieses Define wechselt QMK nur temporär nach LDROM und korrigiert die
dauerhafte Bootauswahl nicht.

Die Python-Werkzeuge liegen neben dem QMK-Repository in `../tools` und benötigen
`hidapi`; für die ISP-Kommandos von `ck351_boot_mode.py` außerdem PyUSB/libusb.
Die folgenden Shell-Aufrufe gehen vom QMK-Repository-Verzeichnis aus. Vor dem
Flashen das bisherige Firmwareimage und die bekannten CONFIG-Werte sichern.

### 1. QMK mit CONFIG-Schreiboption bauen

```sh
qmk compile -kb ck351__ -km default
```

Bei diesem Keyboardnamen wird `ck351___default.bin` erzeugt. Prüfen, dass die
Schreiboption beim Build tatsächlich aktiviert ist, und dieses frisch gebaute
Image für den folgenden Flashvorgang verwenden.

### 2. Originalfirmware nach LDROM umschalten

Während die Originalfirmware läuft:

```sh
sudo ../tools/ck351_boot_mode.py ldrom
lsusb -d 2516:0150
```

Das Werkzeug sendet den gerätespezifischen HID-Trigger an die Originalfirmware.
Die Originalfirmware schreibt dabei CONFIG0 und wählt LDROM dauerhaft aus.
Danach meldet sich der ISP üblicherweise als `2516:0150` statt der Anwendung
`2516:014F`. Falls der ISP nicht antwortet, abziehen und erneut anstecken und die
USB-Identität nochmals prüfen. Die persistente LDROM-Auswahl bleibt bestehen.

### 3. QMK mit dem Nuvoton ISP Tool flashen

Im Nuvoton ISP Tool die USB-Verbindung zum LDROM-ISP herstellen, das gebaute
QMK-Binärimage für **APROM** auswählen und den Schreibvorgang starten. Für diesen
Ablauf weder CONFIG0/CONFIG1 programmieren noch LDROM löschen oder überschreiben.
Nicht pauschal `Erase All` verwenden. Das erfolgreiche Schreiben beziehungsweise
die angebotene Verifikation des APROM-Images kontrollieren.

Nach dem Flashen enthält APROM QMK, CONFIG0 wählt aber weiterhin dauerhaft
LDROM. Auch nach Abziehen/Anstecken läuft deshalb zunächst der ISP, nicht QMK.
Der QMK-HID-Befehl und der QMK-Fn-Akkord sind zu diesem Zeitpunkt noch nicht
verfügbar, da QMK noch nicht ausgeführt wird.

### 4. QMK zunächst temporär starten

Aus dem laufenden LDROM-ISP:

```sh
sudo ../tools/ck351_boot_mode.py aprom
```

Der ISP-Befehl `RUN_APROM` (`0xAB`) setzt die Laufzeit-Bootauswahl und löst einen
Systemreset aus. Er schreibt keine CONFIG-Werte. QMK läuft nun aus APROM,
während die persistente Einstellung noch LDROM ist. Vor dem nächsten Schritt
nicht abziehen: Ein Power-Cycle würde wieder LDROM starten.

### 5. Permanente APROM-Auswahl durch QMK schreiben

In der jetzt laufenden QMK-Firmware einen der folgenden Wege verwenden:

```sh
sudo ../tools/ck351_hid_control.py bootloader
```

Alternativ **Fn zuerst halten, dann rechte Strg + rechte Shift + Pause** drücken.
Eine Haltezeit ist nicht erforderlich.

Beide Wege rufen QMKs `bootloader_jump()` auf. Mit aktiviertem
`CK351_BOOT_CONFIG_WRITE` liest die Funktion CONFIG0 und prüft vor jedem
Schreibvorgang, ob die Zielbits bereits passen. Nur bei Bedarf löscht sie die
Config-Seite und schreibt CONFIG0 mit CBS=`11` (**APROM ohne IAP**) und gesetztem
Bit 1 (**Security Lock aus**). Alle anderen CONFIG0-Bits bleiben erhalten;
CONFIG1 wird vorher gelesen und unverändert neu programmiert. Beide Wörter
werden anschließend zurückgelesen und geprüft.

Beispiel für den beobachteten Ausgangswert:

```text
CONFIG0 vorher: 0xF78FFB7D  dauerhaft LDROM ohne IAP, Security Lock gesetzt
CONFIG0 danach: 0xF78FFBFF  dauerhaft APROM ohne IAP, Security Lock gelöscht
CONFIG1 bleibt: 0x000FFFFF
```

Dieser direkte FMC-Schreibpfad aus QMK verwendet nicht das ISP-Kommando `0xA1`
und unterliegt nicht dessen Software-Schutzbedingung bei gelöschtem Bit 1.

**Wichtig:** Der Aufruf heißt weiterhin `bootloader`: Nach erfolgreicher
CONFIG-Umstellung wählt QMK für den unmittelbar folgenden Systemreset
**temporär LDROM**. Es ist daher erwartetes Verhalten, dass danach noch einmal
der ISP erscheint. Die dauerhafte Auswahl ist jetzt trotzdem APROM.

### 6. CONFIG prüfen und QMK dauerhaft starten

Solange der ISP läuft, können die geschriebenen Werte kontrolliert werden:

```sh
sudo ../tools/ck351_boot_mode.py config-read
```

CONFIG0 sollte bei unveränderten übrigen Bits dem Beispiel `0xF78FFBFF`
entsprechen; CONFIG1 muss dem zuvor gelesenen Wert entsprechen. Dann die
Tastatur abziehen und wieder anstecken. Nach diesem Power-Cycle startet QMK
aus APROM. Alternativ kann `ck351_boot_mode.py aprom` sofort QMK starten;
Abziehen/Anstecken prüft zusätzlich die persistente Bootauswahl.

Die USB-IDs des hier verwendeten CK351-Firmwarestands unterscheiden die Modi:

| VID:PID | Modus |
| --- | --- |
| `2516:014f` | APROM: Originalfirmware beziehungsweise QMK-Anwendung |
| `2516:0150` | LDROM: Nuvoton ISP |

### 7. CONFIG-Schreiboption nach der Umstellung deaktivieren

Nach dem ersten QMK-Flash **und der erfolgreichen permanenten CONFIG-Umstellung
in Schritt 5/6** ist `CK351_BOOT_CONFIG_WRITE` nicht mehr notwendig. Das reine
Flashen von QMK genügt dafür nicht. Sobald Readback und Power-Cycle den
dauerhaften APROM-Start bestätigen, kann die Option für weitere Builds auf
`CK351_BOOT_CONFIG_WRITE = no` gesetzt und QMK erneut gebaut und geflasht werden.
Bei Aktivierung über `config.h` stattdessen das entsprechende Define entfernen.

QMK ändert CONFIG normalerweise nicht; der hier ausdrücklich aktivierte
Schreibpfad ist eine Ausnahme. Auch das Nuvoton ISP Tool ändert CONFIG beim
normalen APROM-Firmware-Flash nicht, solange keine separate CONFIG-Programmierung
oder andere Operation mit CONFIG-Auswirkung ausgewählt wird. Die einmal
gespeicherte APROM-Auswahl bleibt daher bei späteren normalen QMK-Updates erhalten.

Ohne das Flag funktionieren Raw-HID-Bootloader-Befehl und Fn-Akkord weiterhin:
Sie wählen LDROM nur temporär für den Systemreset. Nach Abziehen/Anstecken
startet wieder APROM; die Config-Seite wird dabei nicht gelesen oder geschrieben.

### Risiken und Fehlerfälle

Der CONFIG-Schreibpfad wurde auf dem CK351 vom Nutzer erfolgreich getestet,
bleibt aber potenziell gefährlich: Löschen und Programmieren sind nicht atomar.
Währenddessen die Stromversorgung nicht unterbrechen. Ein Fehler nach dem
Löschen kann unvollständige CONFIG-Werte hinterlassen; es gibt keinen
automatischen Rollback. Bei erkanntem Fehler oder Timeout kehrt QMK ohne Reset
zurück. Eine Erfolgsmeldung der Host-CLI bestätigt beim Bootloader-Kommando nur
das Senden, nicht den erfolgreichen CONFIG-Schreibvorgang; deshalb Readback und
Power-Cycle wie oben prüfen.

Startet die Tastatur nach dem Power-Cycle weiterhin LDROM, prüfen, ob tatsächlich
die QMK-Firmware mit aktiviertem Define geflasht wurde und ob Schritt 5 in der
laufenden QMK-Firmware ausgeführt wurde. Das Flashen allein oder der temporäre
ISP-Befehl `aprom` stellt CONFIG0 nicht dauerhaft um.

## Aufwecken aus USB-Suspend

Zum Aufwecken dient nur die **Pause-Taste** (Matrixposition Zeile 0, Spalte 17),
ohne Fn oder Haltezeit. Während USB-Suspend wird nur die optische Zeile PC5
kurz aktiviert und nur die Pause-Spalte PD4 gelesen. Nach Resume wird wieder
die gesamte Matrix gescannt. `MATRIX_MASKED` blendet unbelegte
optische Positionen aus; normale Keymap-Verarbeitung ist dort nicht aktiv.
Der Bootloader-Akkord Fn + rechte Strg + rechte Shift +
Pause bleibt unverändert.

`NO_USB_STARTUP_CHECK = no` aktiviert im ChibiOS-QMK-Pfad die Suspend-Schleife
und deren Remote-Wakeup-Prüfung. Mit `yes` werden beide übersprungen; das war
auch eine mögliche Ursache für nicht ausgeführte Suspend-Abschalthooks.

Mit `no` wurde früher beobachtet, dass die Tastatur nach dem Anstecken nicht
reagierte, wenn nicht sofort eine Taste gedrückt wurde. Dieser Startfehler ist
noch nicht behoben oder eindeutig zugeordnet. Den aktuellen Stand deshalb auch
ohne sofortigen Tastendruck nach dem Anstecken testen. `yes` würde im aktuellen
Stack jedoch die Suspend-Schleife und damit diesen Wakeup-Pfad deaktivieren.
`CK351_BOOT_CONFIG_WRITE = no` bleibt für diese Tests gesetzt; CONFIG wird nicht
geschrieben.

Der Host muss USB Remote Wakeup für die Tastatur freigeben. Unter Linux ist
dafür unter anderem die Einstellung `power/wakeup` am zugehörigen USB-Gerät
relevant; BIOS/UEFI, USB-Port und Hubs müssen Aufwecken ebenfalls unterstützen.
USB-Spannung im Schlafmodus allein garantiert diese Freigabe nicht.
Mit `NUC121_USB_KEEP_PHY_ON_SUSPEND` bleibt der USB-PHY bei der CK351 im
Suspend eingeschaltet. Das allein verhinderte das sofortige Aufwachen nicht.
Der Wakeup-Pfad setzt `PHYEN` weiterhin vor dem 10-ms-Resume-Signal.
Mit der Matrixmaske wurde Aufwecken per Taste aus S3 (`deep`) bestätigt.
Unter `s2idle` funktionierte Aufwecken per Taste in diesem Test nicht.
Zum Testen den Rechner in Suspend versetzen, 15 Sekunden warten und erst
dann Pause drücken. Aufwecken nach dem Herunterfahren (S5) separat
testen: Es hängt von der Plattform und dem USB-Port ab.
LED-Versorgung, LED-Scan-Timer und LED-Takt werden im Suspend abgeschaltet.
USB und der Systemtimer bleiben für Wakeup und die periodische Abfrage aktiv.

Mit `CK351_USB_DEBUG` hält die Firmware jeden geräteinitiierten Wakeup-Versuch
fest: Der Zähler steigt und die Matrix des letzten Versuchs bleibt im RAM.
Für die Diagnose USB-Wakeup einschalten, einmal ohne Tastendruck suspendieren
und nach dem Aufwachen mit dem passenden ELF in GDB auslesen (vor einem Reset):

```gdb
x/13wx &ck351_usb_wakeup_trace
```

Wort 1 ist der Zähler seit dem Mikrocontroller-Reset. Die nächsten sechs
Wörter sind die entprellten und maskierten Matrixzeilen, danach folgen die
sechs unmaskierten rohen Zeilen. Während USB-Suspend wird nur das Pause-Bit
neu gescannt; andere Bits im Mitschnitt sind keine frischen Messwerte.
Bit 0 steht jeweils für Spalte 0. Bei Zähler null wurde kein geräteinitiierter
Wakeup-Versuch erfasst.

## Raw HID RGB protocol

Raw HID reports are 32 bytes. Multi-byte fields are not used; RGB channels are
8-bit values. Responses contain `command | 0x80` in byte 0 and a status in byte
1 (`0` success, `1` unknown command, `2` invalid LED index). Other response
bytes are zero.

| Command | Request bytes | Description |
| --- | --- | --- |
| `0x01` | `[0]=cmd, [1]=LED index, [2]=R, [3]=G, [4]=B` | Set LED 0-107 and take control from QMK RGB effects |
| `0x02` | `[0]=cmd, [1]=R, [2]=G, [3]=B` | Set all LEDs and take control from QMK RGB effects |
| `0x03` | `[0]=cmd` | Resume the QMK RGB-matrix mode |

The Raw HID helper at `../tools/ck351_hid_control.py` requires Python and `hidapi`
(`python -m pip install hidapi`). Its full command and protocol guide is in
`../tools/ck351_hid_control.md`. Examples from the QMK repository root:

```sh
python3 ../tools/ck351_hid_control.py all 255 0 0
python3 ../tools/ck351_hid_control.py set 17 0 255 64
python3 ../tools/ck351_hid_control.py resume
```
