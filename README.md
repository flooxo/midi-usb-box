# midi-usb-box

### DIY MIDI Stompbox
This project is a DIY stompbox with 8 different knobs with each individual leds. The connection between Comupert and the box is done via USB. An Arduino Pro Micro is used, which has an ATmega32U4 chip and can therefore be recognized as a MIDI device. <br />
The bottom row of leds is wired to the switches and only shows their position. The top row is controlled by the firmware and lights up while the function of its switch is active.

### Usage
The box works as a normal USB midi device in any application. What each switch does is set in the browser, on the page "Box" of [riffws](https://github.com/flooxo/riffws), and stored in the box itself.

There are two pages with eight switches each. Out of the box they are set to:

| Switch | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Page 1 (riffws) | start / stop | mute | page back | page forward | loop | slower | restart | next song |
| Page 2 (midi) | note 48 | note 50 | page back | page forward | note 56 | note 58 | note 60 | note 62 |

After a page change led 1 or 2 blinks briefly to show the new page. Each switch can control riffws, change the page, or send a midi note or control change that toggles between on and off.

### Flashing
Connect the box via USB and run this with [PlatformIO](https://platformio.org):

```sh
pio run -t upload
```

### Protocol
Notes and control changes are sent on channel 1. riffws actions are sent as control change `102 + action` on channel 16, with the actions 0 start/stop, 1 mute, 2 restart, 3 next song, 4 loop, 5 slower, 6 faster.

Settings use SysEx messages of the form `F0 7D 4D 42 <command> <data> F7`:

| Command | Direction | Data |
|---|---|---|
| `01` hello | to box | 1 while the settings page is open, otherwise 0. The box answers with `02` |
| `02` config | from box | protocol version, current page, then type and number for all 16 assignments |
| `03` assign | to box | page, switch, type, number. Saves and answers with `02` |
| `04` state | to box | action, 1 or 0. Controls the led of that riffws action |
| `05` tapped | from box | page, switch, new page. Only while the settings page is open |

Types: 0 none, 1 page back, 2 page forward, 3 riffws action, 4 note, 5 control change.

### Compontents
 * Arduino Pro Micro (x1)
 * 3PDT footswitch (x8)
 * 5v LED Diode 5mm (x8)
 * Restistor (suitable for the led) (x8)
 * USB jack cable with mounting hole
 * cabels
 * alu case

### Pictures

![637844104465314966](https://user-images.githubusercontent.com/93255373/161239817-a22f2776-54da-45a6-b733-dc5721c037aa.png)
*front*

![637844104431340504](https://user-images.githubusercontent.com/93255373/161239829-ff3d6ac8-c2dd-4e9c-8155-f2ba8629a12c.png)
*back*

![637844104396629558](https://user-images.githubusercontent.com/93255373/161239795-3661ec4b-9236-45d0-b6a5-59279ebaddb5.png)
*inside*

![Mein Film](https://user-images.githubusercontent.com/93255373/178137740-21643b2b-702a-4f08-af16-9c4b1f65bde6.gif) <br />
*short demo*

### Circute Diagram
![SmartSelect_20220710-095550_Samsung Notes](https://user-images.githubusercontent.com/93255373/178136307-28f960a3-46dd-415c-aee6-435eb54c8961.jpg)

- - - -
###### all information without guarantee of correctness, is only my hobby on the side; for questions, suggestions or improvements please contact me
