# Settings

Every option of CarPlay / Android Auto in the car. To get there: hold <kbd>BACK</kbd> → press <kbd>OPTION</kbd> → **Settings**.

Options marked **\*** take effect after a restart (**System** > **Reboot**). Your settings stay when you update.

[Connections](#connections) · [Display](#display) · [Sound](#sound) · [Interaction](#interaction) · [Navigation](#navigation) ·
[System](#system)

## Connections

| Option | What it does | Default |
|---|---|---|
| Wired (uses USB) | The phones that were plugged in, a tick for each one to use. **Limit supplied power for connected device**: some cars lose an iPhone from USB the moment it is offered 1000 mA. **Manage USB devices** forgets phones. | |
| Wireless (uses Bluetooth and Wi-Fi) | The phones paired with the car, a tick for each one to use without a cable ([docs/WIRELESS.md](WIRELESS.md)). **Manage Bluetooth devices** opens iDrive's own page. | |
| Bring session to front | When CarPlay / Android Auto opens by itself: Never, Only at startup (the first phone after the car starts) or Always. | Only at startup |
| Keep phone connected \* | Automatic: CarPlay calls go through CarPlay, without the car's Bluetooth. Always: calls go over Bluetooth. Android Auto always keeps Bluetooth. | Automatic |

## Display

| Option | What it does | Default |
|---|---|---|
| Layout | Full screen, Split screen (leaves room for iDrive's split screen) or MINI (leaves the round display's edges free). From the next connection. | Full screen |
| Driver side | Which side the CarPlay dock and the Android Auto bar sit on. Automatic follows the car. | Automatic |
| Suggested Appearance | Light or dark maps. Automatic follows the headlights. | Automatic |
| Overlay | A box with trip data, vehicle data or both over the picture. | None |
| Show overlay on the left side | Moves the box to the left, clear of the phone's navigation bar. | Off |
| Rounded corners in CarPlay | Rounded screen corners instead of square ones. From the next connection. | Off |
| Android Auto DPI | Size of Android Auto's text and icons, 100 to 200. Changing it reconnects the phone. | 150 |

## Sound

| Option | What it does | Default |
|---|---|---|
| Listen to CarPlay / Android Auto | Switches the car's sound to the phone and starts playing. Greyed out without a phone. | – |
| Audio gain | Makes the phone's music and navigation louder or quieter than other sources, −24 to +24 dB. Calls aren't affected. | 0 dB |
| Mute audio when announcing navigation | Off: the music gets quieter during a navigation prompt. On: it is muted. | Off |
| Music in navigation | How loud the music stays during a navigation prompt or system sound, 0 to 100 % in 5 % steps. Greyed out while the music is muted instead. | 25 % |
| Resume playback when session starts | When the phone connects, the car switches to its sound and starts playing. | On |
| Always resume playback when displaying the image | If the phone was playing when you went to iDrive, coming back switches the sound back to the phone and carries on. | Off |
| Restore audio source when session ends | When the phone disconnects, the car goes back to the source you had before. | On |
| Playback method \* | Which of the car's sources plays the phone's sound: Automatic (F3, Online Entertainment) or Legacy (F6). | Automatic |

## Interaction

| Option | What it does | Default |
|---|---|---|
| Controller and steering wheel buttons | What the car's buttons do for the phone, a tick for each one: see below. | |
| Use controller touchpad in CarPlay / Android Auto | Swipe up or down to turn, left or right to tilt, double tap to push. | Off |
| Touchpad moves a cursor (iPhone: after reconnect) | The controller's pad works as a laptop's touchpad: a round cursor, gone after 5 s without moving. A tap on the pad or a push = tap at the cursor, two fingers apart / together = zoom at the cursor, two fingers the same way = scroll or move the map (no click meanwhile, nor by a push), a tap and at once a finger that moves = hold and drag. Turn, tilt or <kbd>BACK</kbd> takes the cursor away. In Android Auto it counts from the next time the picture is shown; in CarPlay once the iPhone is connected again. Not in split screen or MINI layout. Ticking this unticks the option above, and the other way round. | Off |
| Touchpad sensitivity | How far the cursor and two fingers on the pad go: 0 % half as far, 100 % twice as far as 50 %. Greyed out without the option above. | 50 % |
| Two fingers: move the map while zooming (test) | Off: two fingers on the pad either zoom or scroll; taken for a scroll at first, they still change to a zoom. On: the same, but a zoom also goes where the fingers go. A scroll is one finger on the phone both ways | Off |
| BMW app should | What the car icon in CarPlay / Android Auto does: Send BACK, Send MENU, Shortcut 8 or Do nothing. | Send BACK |

**Controller and steering wheel buttons**

| Button | Ticked | Default |
|---|---|---|
| <kbd>MEDIA</kbd>, <kbd>NAV</kbd> | Opens the phone's music or navigation app while a phone is connected. | Off |
| <kbd>TEL</kbd> | Opens the phone's dialer, only when no phone is connected to iDrive over Bluetooth. | Off |
| <kbd>MENU</kbd>, Controller long press | Opens the phone's home screen, in CarPlay the Dashboard. With <kbd>MENU</kbd> ticked, hold <kbd>BACK</kbd> for iDrive. | Off |
| <kbd>BACK</kbd> long press | Opens CarPlay / Android Auto from iDrive. Unticked: <kbd>BACK</kbd> works only as in normal iDrive. | On |
| Voice button long press | Opens Siri or Gemini. Unticked: it stays BMW voice control. | On |

## Navigation

| Option | What it does | Default |
|---|---|---|
| Show directions in cluster / HUD | Turn arrow, distance and street in the instrument cluster and the head-up display ([docs/CLUSTER-GUIDANCE.md](CLUSTER-GUIDANCE.md)). | On |
| Show speed limit | Waze only: the speed limit sign on Waze's map next to the arrow, while the map is on screen. It's the map's limit, not the car's own sign. | Off |
| Offer CarPlay / Android Auto data from vehicle's GPS \* | The phone's maps take the car's position instead of the phone's GPS. CarPlay also gets the car's speed and, where the car gives wheel and yaw data, a position in tunnels ([details](CARPLAY.md#the-cars-gps)). | Off |
| Dead reckoning | What was learned of your car's wheels and turns for tunnels. **Reset dead reckoning learning** starts again. Greyed out without the option above. | |

## System

| Option | What it does | Default |
|---|---|---|
| Developer Options > Logging > Enable persistent logging \* | Keeps the logs after a restart, for bug reports (up to 20 MB). | Off |
| Developer Options > Enable web interface on port 8000 | iDrive in a laptop's browser over the ENET cable ([docs/REMOTE.md](REMOTE.md)). | Off |
| Developer Options > Enable SSH and SFTP on port 8000 | SSH and file access with the web interface's user and password ([docs/REMOTE.md](REMOTE.md)). | Off |
| Developer Options > Decode picture in software \* | Decodes the picture with the NBT's processor instead of its video chip. | Off |
| Developer Options > Limit display rate to 30 FPS \* | Asks the phone for 30 frames per second instead of up to 60. | Off |
| Developer Options > Show frame rate | A small box with the pictures shown per second. | Off |
| Reset | Puts every option back to its default (asks first). Phones have to be ticked again. | |
| Reboot | Restarts the NBT (asks first). | |
| About | The version in each slot, and a button to reboot into the other one. | |
| Uninstall | Removes CarPlay / Android Auto at the next restart (asks first). | |
