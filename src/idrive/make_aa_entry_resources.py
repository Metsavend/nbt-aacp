"""Build the local NbtAndroidAuto plugin package (XML, manifest, text/image zips). Never installs anything.
Usage: python make_aa_entry_resources.py <output-dir>   (libNbtAndroidAuto.so is built separately in the QNX VM)
Text ids 2..9 are the status lines (50..56, 230..: the settings pages; checkbox texts are in the XML) the plugin switches between (aa_entry_plugin.cpp kTxt*)."""
from pathlib import Path
import shutil
import sys
import zipfile
import xml.etree.ElementTree as ET

source = Path(__file__).resolve().parent
output = Path(sys.argv[1]).resolve()
output.mkdir(parents=True, exist_ok=True)
for name in ('NbtAndroidAuto.xml', 'NbtAndroidAuto.manifest'):
    ET.parse(source / name)
    shutil.copyfile(source / name, output / name)
# keep every line short: the page shows about 25 characters per line (car 2026-11-08)
GERMAN = {
    1: 'CarPlay / Android Auto',
    2: 'Telefon per USB verbinden',
    3: 'Kein Telefon verbunden',
    4: 'Wird gestartet ...',
    5: 'Geraet verbunden',   # session running (back since 2026-12-04, user; a space 2026-11-30 to 12-04)
    6: 'Telefon neu anstecken',
    7: 'Geraet nicht unterstuetzt',
    8: 'Dienst laeuft nicht',
    9: 'Nur das Telefon anstecken',
    10: 'Bildmodus',
    11: 'Split screen',
    12: 'Full width',
    13: 'Tipp: 16:9 + Split-Screen',
    14: 'Breitbild: etwas weicher',
    15: 'Wechsel: Telefon abziehen',
    16: 'Split screen (aktiv)',
    17: 'Full width (aktiv)',
    18: 'Bildmodus gespeichert',
    19: 'Dienst neu starten',
    20: 'Dienst startet neu',
    21: 'System neu starten',
    22: 'Head Unit jetzt neu starten?',
    23: 'Jetzt neu starten',
    24: 'Startet neu ...',
    25: 'Erst 30 s nach dem Start',
    26: 'Neustart laeuft bereits',
    27: 'Seite erneut oeffnen',
    28: 'Diagnoseserver nicht erreichbar',
    29: 'Neustart abgelehnt',
    30: 'Keine Antwort vom Diagnoseserver',
    31: 'Start at boot: on',
    32: 'Start at boot: off',
    33: 'Setting saved',
    34: 'Start at boot',
    35: 'Show widget at startup: on',
    36: 'Show widget at startup: off',
    37: 'Show widget at startup',
    38: 'Decoder: Software',
    39: 'Decoder: Hardware',
    40: 'Decoder',
    41: 'Widget size: Full width',
    42: 'Widget size: Small',
    43: 'Widget size: Trip only',
    44: 'Widget size: Car only',
    45: 'Widget size',
    46: 'Bitte System neu starten',
    50: 'Einstellungen',
    52: 'Zuruecksetzen',
    53: 'Alle Werte zuruecksetzen?',
    54: 'Ja',
    55: 'Nein',
    56: 'Neustart',
    57: 'Apple CarPlay',
    58: 'Android Auto',
    59: 'CarPlay / Android Auto hoeren',
    60: 'Apple CarPlay hoeren',
    61: 'Android Auto hoeren',
    62: 'Einstellungen',
    63: 'Einstellungen',
    67: 'OPTION druecken fuer Einstellungen',
    # Developer Options: the note on the *
    80: 'Optionen mit * gelten nach System > Neustart',
    # the main page, under the OPTION hint (user 2026-12-06): what a long BACK does there
    109: 'BACK halten fuer iDrive',
    # About (Settings, user 2026-12-06)
    144: 'Info',
    145: 'NBT AACP, CarPlay und Android Auto fuer BMW NBT',
    146: '\u00a9 2026 Valentin Radu | Contributor: Rainer Tok',
    147: 'https://github.com/valinet/nbt-android-auto',
    148: 'Freie Software, nur nicht-kommerzielle Nutzung.',
    150: 'Neu starten und Slot A verwenden',
    151: 'Neu starten und Slot B verwenden',
    152: 'Head Unit neu starten und Slot A verwenden?',
    153: 'Head Unit neu starten und Slot B verwenden?',
    # Logging (page 56, user 2026-12-07): the row and title, the note on the * (the checkbox's text is in the XML)
    162: 'Protokollierung',
    163: '* Gilt nach einem Neustart',
    204: 'Koppelnavigation',
    205: 'Koppelnavigation neu anlernen',
    206: 'Koppelnavigation neu anlernen?',
    # the menu of 2026-12-21 (owner): page titles, the rows that open a page, the grey lines (NbtAndroidAuto.xml's text
    # models 6000 ..; checkbox texts are in the XML, a value row's and its options' texts in settings.hpp)
    230: 'Verbindungen',
    231: 'Anzeige',
    232: 'Ton',
    233: 'Bedienung',
    234: 'Navigation',
    235: 'System',
    236: 'USB',
    237: 'Drahtlos',
    238: 'CarPlay / Android Auto ueber USB mit:',
    240: 'USB-Geraete verwalten',
    241: 'Diese USB-Geraete vergessen:',
    242: 'OK',
    243: 'CarPlay / Android Auto drahtlos mit:',
    245: 'Bluetooth-Geraete verwalten',
    251: 'Sitzung in den Vordergrund',
    252: 'Reboot head unit for changes to take effect.',
    257: 'Telefon verbunden halten',
    263: 'Layout',
    268: 'Fahrerseite',
    269: 'Suggested Appearance',
    277: 'Overlay',
    284: 'Wiedergabemethode',
    285: 'Controller-Tasten in einer Sitzung weiterleiten',
    290: 'Tasten weiterleiten',
    298: 'BMW-App',
    299: 'Entwickleroptionen',
    300: 'Deinstallieren',
    301: 'CarPlay / Android Auto entfernen?',
    302: 'Deinstallation konnte nicht vorgemerkt werden',
    305: 'USB-Geraet nicht aktiv',
    310: 'HUD-Pfeilstil',
    311: 'HUD-Kopfzeile',
    312: 'HUD-Elemente',
    313: 'HUD-Hardwaremodus',
    314: 'Update von USB',
    315: 'Update von USB installieren',
    316: 'Update von USB installieren und neu starten?',
}
ENGLISH = {
    1: 'CarPlay / Android Auto',
    2: 'Connect phone via USB',
    3: 'No phone connected',
    4: 'Starting ...',
    5: 'Device connected',   # session running (back since 2026-12-04, user)
    6: 'Reconnect the phone',
    7: 'Unsupported device',
    8: 'Service not running',
    9: 'Connect only the phone',
    10: 'Picture mode',
    11: 'Split screen',
    12: 'Full width',
    13: 'Tip: 16:9 + split screen',
    14: 'Widescreen: a bit softer',
    15: 'To switch: unplug phone',
    16: 'Split screen (active)',
    17: 'Full width (active)',
    18: 'Picture mode saved',
    19: 'Restart service',
    20: 'Service restarting',
    21: 'Restart system',
    22: 'Reboot head unit now?',
    23: 'Restart now',
    24: 'Rebooting ...',
    25: 'Not yet: 30 s after boot',
    26: 'Restart already running',
    27: 'Open the page again',
    28: 'Diagnostic server not reachable',
    29: 'Reset refused by the unit',
    30: 'No answer from diagnostic server',
    31: 'Start at boot: on',
    32: 'Start at boot: off',
    33: 'Setting saved',
    34: 'Start at boot',
    35: 'Show widget at startup: on',
    36: 'Show widget at startup: off',
    37: 'Show widget at startup',
    38: 'Decoder: Software',
    39: 'Decoder: Hardware',
    40: 'Decoder',
    41: 'Widget size: Full width',
    42: 'Widget size: Small',
    43: 'Widget size: Trip only',
    44: 'Widget size: Car only',
    45: 'Widget size',
    46: 'Please restart the system',
    50: 'Settings',
    52: 'Reset',
    53: 'Reset all values?',
    54: 'Yes',
    55: 'No',
    56: 'Reboot',
    57: 'Apple CarPlay',
    58: 'Android Auto',
    59: 'Listen to CarPlay / Android Auto',
    60: 'Listen to Apple CarPlay',
    61: 'Listen to Android Auto',
    62: 'Settings',
    63: 'Settings',
    67: 'Press OPTION for settings',
    80: 'Options marked * apply after System > Reboot',
    109: 'Hold BACK for iDrive',
    # About (Settings, user 2026-12-06; 145..148 the user's words, 2026-12-07)
    144: 'About',
    145: 'NBT AACP, CarPlay and Android Auto for BMW NBT',
    146: '\u00a9 2026 Valentin Radu | Contributor: Rainer Tok',
    147: 'https://github.com/valinet/nbt-android-auto',
    148: 'This is free software, non-commercial use only.',
    150: 'Reboot and use slot A',
    151: 'Reboot and use slot B',
    152: 'Reboot head unit and use slot A?',
    153: 'Reboot head unit and use slot B?',
    # Logging (page 56, user 2026-12-07): the row and title, the note on the * (the checkbox's text is in the XML)
    162: 'Logging',
    163: '* Applies after a reboot',
    # Dead reckoning (pages 61 and 62, user 2026-12-15)
    204: 'Dead reckoning',
    205: 'Reset dead reckoning learning',
    206: 'Reset dead reckoning learning?',
    # the menu of 2026-12-21: see the German texts above
    230: 'Connections',
    231: 'Display',
    232: 'Sound',
    233: 'Interaction',
    234: 'Navigation',
    235: 'System',
    236: 'Wired (uses USB)',
    237: 'Wireless (uses Bluetooth and Wi-Fi)',
    238: 'Use CarPlay / Android Auto over USB with:',
    240: 'Manage USB devices',
    241: 'Forget the following USB devices:',
    242: 'OK',
    243: 'Use CarPlay / Android Auto wirelessly with:',
    245: 'Manage Bluetooth devices',
    251: 'Bring session to front',
    252: 'Reboot head unit for changes to take effect.',
    257: 'Keep telephone connected',
    263: 'Layout',
    268: 'Driver side',
    269: 'Suggested Appearance',
    277: 'Overlay',
    284: 'Playback method',
    285: 'Forward controller buttons when a session is running',
    290: 'Forward buttons',
    298: 'BMW app',
    299: 'Developer Options',
    300: 'Uninstall',
    301: 'Uninstall CarPlay / Android Auto support?',
    302: 'Could not queue the uninstall',
    303: '(no entries)',
    305: 'USB device not enabled',
    310: 'HUD arrow style',
    311: 'HUD top line',
    312: 'HUD elements',
    313: 'HUD hardware mode',
    314: 'Update from USB',
    315: 'Install update from USB',
    316: 'Install update from USB and reboot?',
}
# Page titles (model 759) with six leading spaces: the MINI theme's arc crosses the plain title start there
# (owner's F56, issue #14, photo 06). Separate ids: the menu entry (text 1) and the Multimedia row (57 / 58) keep
# their normal alignment. aa_entry_plugin.cpp: kTxtPageTitleAny / kTxtPageTitleCarPlay / kTxtPageTitleAndroid.
for texts in (GERMAN, ENGLISH):
    texts[400] = '          ' + texts[1]
    texts[401] = '      ' + texts[57]
    texts[402] = '      ' + texts[58]
# "Android Auto DPI" (Developer Options, user 2026-12-08): the gauge's text by its value, 100 .. 200 in 10 DPI steps
# (aa_entry_plugin.cpp kDpi: DPI_FIRST + step)
DPI_FIRST = 164
for texts, row in ((ENGLISH, 'Android Auto DPI: %d'), (GERMAN, 'Android Auto DPI: %d')):
    for i in range(11):
        texts[DPI_FIRST + i] = row % (100 + 10 * i)
# "Audio gain" (Sound, user 2026-12-08): the gauge's text by its value, -24 .. +24 dB in 3 dB steps
# (aa_entry_plugin.cpp kGain: GAIN_FIRST + step; 175 .. 191, 183 = 0 dB)
GAIN_FIRST = 175
for texts, prefix in ((ENGLISH, 'Audio gain'), (GERMAN, 'Lautstaerke')):
    for i in range(17):
        db = -24 + 3 * i
        texts[GAIN_FIRST + i] = '%s: %s dB' % (prefix, '0' if db == 0 else '%+d' % db)
# "Music volume during navigation" (Navigation): the gauge's text by its value, 0 .. 100 % in 5 % steps
# (aa_entry_plugin.cpp kDuck: DUCK_FIRST + step; 320 .. 340, 325 = 25 %)
DUCK_FIRST = 320
for texts, prefix in ((ENGLISH, 'Music in navigation'), (GERMAN, 'Musik bei Ansage')):
    for i in range(21):
        texts[DUCK_FIRST + i] = '%s: %d%%' % (prefix, 5 * i)
# "Touchpad sensitivity" (Interaction, user 2026-12-30): the gauge's text by its value, 0 .. 100 % in steps of 10
# (aa_entry_plugin.cpp kPad: PAD_FIRST + step; 350 .. 360, 355 = 50 %)
PAD_FIRST = 350
for texts, name in ((ENGLISH, 'Touchpad sensitivity'), (GERMAN, 'Touchpad-Empfindlichkeit')):
    for i in range(11):
        texts[PAD_FIRST + i] = '%s: %d %%' % (name, 10 * i)
# "Navigation gain" (Sound): -24 .. +24 dB in 3 dB steps (370 .. 386, 378 = 0 dB)
NAV_GAIN_FIRST = 370
for texts, prefix in ((ENGLISH, 'Navigation gain'), (GERMAN, 'Navi-Lautstaerke')):
    for i in range(17):
        db = -24 + 3 * i
        texts[NAV_GAIN_FIRST + i] = '%s: %s dB' % (prefix, '0' if db == 0 else '%+d' % db)
languages = ['de', 'en-UK', 'en-US', 'es-US', 'es-ES', 'fr-FR', 'fr-CA', 'it', 'pt', 'ru']
with zipfile.ZipFile(output / 'NbtAndroidAuto_ALL_Texts.zip', 'w', zipfile.ZIP_DEFLATED) as archive:
    for language in languages:
        texts = GERMAN if language == 'de' else ENGLISH
        body = '100000=' + language + '\n' + ''.join('%d=%s\n' % (k, v) for k, v in sorted(texts.items()))
        archive.writestr(language + '.txt', body)
with zipfile.ZipFile(output / 'NbtAndroidAuto_ALL_Images.zip', 'w'):
    pass
print('Local package resources created:', output)
