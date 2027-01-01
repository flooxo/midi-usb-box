/**
 * MIDI stompbox: eight footswitches, two pages, configurable from the browser.
 * https://github.com/flooxo/midi-usb-box
 *
 * The switches latch electrically: every stomp flips the contact.
 * So each change counts as one stomp, no matter in which direction.
 * The protocol spoken with the web app is described in the README.
 */
#include <Bounce2.h>
#include <EEPROM.h>
#include "MIDIUSB.h"

const uint8_t SWITCHES = 8, PAGES = 2, LEDS = 4;
const uint8_t SWITCH_PIN[SWITCHES] = {9, 2, 3, 4, 5, 6, 7, 8};
const uint8_t LED_PIN[LEDS] = {10, 16, 14, 15};  // only the top row can be controlled

enum Type : uint8_t { NONE, PREV_PAGE, NEXT_PAGE, RIFFWS, NOTE, CONTROL, TYPES };
struct Assignment { uint8_t type, number; };

const Assignment DEFAULTS[PAGES][SWITCHES] = {
    {{RIFFWS, 0}, {RIFFWS, 1}, {PREV_PAGE, 0}, {NEXT_PAGE, 0}, {RIFFWS, 4}, {RIFFWS, 5}, {RIFFWS, 2}, {RIFFWS, 3}},
    {{NOTE, 48}, {NOTE, 50}, {PREV_PAGE, 0}, {NEXT_PAGE, 0}, {NOTE, 56}, {NOTE, 58}, {NOTE, 60}, {NOTE, 62}},
};

// riffws actions are sent as control change 102 to 108 on channel 16
const uint8_t RIFFWS_CHANNEL = 15, RIFFWS_CC = 102, RIFFWS_ACTIONS = 7;

// SysEx: F0 7D 'M' 'B' <command> ... F7
enum Command : uint8_t { HELLO = 1, CONFIG, ASSIGN, STATE, TAPPED };
const uint8_t PROTOCOL = 1;

const int EEPROM_MARK = 0, EEPROM_MAP = 1;
const uint8_t MARK = 0xB1;
const unsigned long PAGE_BLINK_MS = 600;

Bounce switches[SWITCHES];
Assignment assignments[PAGES][SWITCHES];
uint8_t page = 0;
uint8_t active[PAGES] = {0, 0};  // one bit per switch: effect on or off
uint8_t riffwsState = 0;         // one bit per riffws action, reported by riffws
bool editing = false;            // settings page is open and wants to see stomps
unsigned long pageChangedAt = 0;
bool showPage = true;

//--------------------| storage |--------------------//
void loadAssignments() {
    if (EEPROM.read(EEPROM_MARK) == MARK) {
        EEPROM.get(EEPROM_MAP, assignments);
        return;
    }
    memcpy(assignments, DEFAULTS, sizeof(assignments));
    EEPROM.put(EEPROM_MAP, assignments);
    EEPROM.update(EEPROM_MARK, MARK);
}

//--------------------| MIDI out |--------------------//
void sendEvent(uint8_t status, uint8_t channel, uint8_t a, uint8_t b) {
    midiEventPacket_t event = {(uint8_t)(status >> 4), (uint8_t)(status | channel), a, b};
    MidiUSB.sendMIDI(event);
    MidiUSB.flush();
}

/** Wraps header, data and end byte into USB MIDI packets of three bytes each. */
void sendSysEx(uint8_t command, const uint8_t *data, uint8_t length) {
    const uint8_t head[] = {0xF0, 0x7D, 'M', 'B', command};
    const uint8_t total = sizeof(head) + length + 1;
    uint8_t part[3], filled = 0;
    for (uint8_t i = 0; i < total; i++) {
        part[filled++] = i < sizeof(head) ? head[i] : i < total - 1 ? data[i - sizeof(head)] : 0xF7;
        const bool last = i == total - 1;
        if (filled < 3 && !last) continue;
        midiEventPacket_t packet = {(uint8_t)(last ? 4 + filled : 4), part[0],
                                    (uint8_t)(filled > 1 ? part[1] : 0), (uint8_t)(filled > 2 ? part[2] : 0)};
        MidiUSB.sendMIDI(packet);
        filled = 0;
    }
    MidiUSB.flush();
}

/** Switches the effect behind a note or control change on or off. */
void sendEffect(const Assignment &a, bool on) {
    if (a.type == CONTROL) sendEvent(0xB0, 0, a.number, on ? 127 : 0);
    else sendEvent(on ? 0x90 : 0x80, 0, a.number, on ? 127 : 0);
}

void sendConfig() {
    uint8_t data[2 + sizeof(assignments)] = {PROTOCOL, page};
    memcpy(data + 2, assignments, sizeof(assignments));
    sendSysEx(CONFIG, data, sizeof(data));
}

//--------------------| MIDI in |--------------------//
void handleSysEx(const uint8_t *m, uint8_t length) {
    if (length < 6 || m[0] != 0xF0 || m[1] != 0x7D || m[2] != 'M' || m[3] != 'B') return;
    const uint8_t *arg = m + 5;
    const uint8_t args = length - 6;

    if (m[4] == HELLO && args == 1) {
        editing = arg[0];
        sendConfig();
    } else if (m[4] == ASSIGN && args == 4) {
        if (arg[0] >= PAGES || arg[1] >= SWITCHES || arg[2] >= TYPES) return;
        if (arg[2] == RIFFWS && arg[3] >= RIFFWS_ACTIONS) return;
        Assignment &a = assignments[arg[0]][arg[1]];
        if (bitRead(active[arg[0]], arg[1])) sendEffect(a, false);  // otherwise the old effect would stay on
        bitClear(active[arg[0]], arg[1]);
        a = {arg[2], arg[3]};
        EEPROM.put(EEPROM_MAP, assignments);  // only writes bytes that changed
        sendConfig();
    } else if (m[4] == STATE && args == 2 && arg[0] < RIFFWS_ACTIONS) {
        bitWrite(riffwsState, arg[0], arg[1] ? 1 : 0);
    }
}

void receive() {
    static uint8_t message[16], length = 0;
    for (;;) {
        const midiEventPacket_t packet = MidiUSB.read();
        const uint8_t code = packet.header & 0x0F;
        if (packet.header == 0) return;
        if (code < 4 || code > 7) continue;  // not SysEx
        const uint8_t bytes[3] = {packet.byte1, packet.byte2, packet.byte3};
        const uint8_t count = code == 4 ? 3 : code - 4;
        for (uint8_t i = 0; i < count; i++) {
            if (bytes[i] == 0xF0) length = 0;
            if (length < sizeof(message)) message[length] = bytes[i];
            if (length < 255) length++;
        }
        if (code == 4) continue;
        if (length <= sizeof(message)) handleSysEx(message, length);
        length = 0;
    }
}

//--------------------| switches |--------------------//
void changePage(int8_t step) {
    page = (page + PAGES + step) % PAGES;
    pageChangedAt = millis();
    showPage = true;
}

void tap(uint8_t n) {
    const uint8_t tappedPage = page;
    const Assignment a = assignments[page][n];
    switch (a.type) {
        case PREV_PAGE: changePage(-1); break;
        case NEXT_PAGE: changePage(1); break;
        case RIFFWS: sendEvent(0xB0, RIFFWS_CHANNEL, RIFFWS_CC + a.number, 127); break;
        case NOTE:
        case CONTROL: {
            active[page] ^= 1 << n;
            sendEffect(a, bitRead(active[page], n));
            break;
        }
    }
    if (editing) {
        const uint8_t data[] = {tappedPage, n, page};
        sendSysEx(TAPPED, data, sizeof(data));
    }
}

//--------------------| LEDs |--------------------//
bool ledFor(uint8_t n) {
    const Assignment a = assignments[page][n];
    if (a.type == RIFFWS) return bitRead(riffwsState, a.number);
    return (a.type == NOTE || a.type == CONTROL) && bitRead(active[page], n);
}

void updateLeds() {
    const unsigned long elapsed = millis() - pageChangedAt;
    if (elapsed >= PAGE_BLINK_MS) showPage = false;
    for (uint8_t i = 0; i < LEDS; i++) {
        // After a page change LED 1 or 2 blinks briefly to show the new page
        const bool on = showPage ? i == page && (elapsed / 100) % 2 == 0 : ledFor(i);
        digitalWrite(LED_PIN[i], on);
    }
}

//--------------------| main |--------------------//
void setup() {
    for (uint8_t i = 0; i < SWITCHES; i++) pinMode(SWITCH_PIN[i], INPUT_PULLUP);
    delay(10);  // let the pull-ups settle, so the position at power-up is not taken for a stomp
    for (uint8_t i = 0; i < SWITCHES; i++) {
        switches[i].attach(SWITCH_PIN[i], INPUT_PULLUP);
        switches[i].interval(5);
    }
    for (uint8_t i = 0; i < LEDS; i++) pinMode(LED_PIN[i], OUTPUT);
    loadAssignments();
    pageChangedAt = millis();
}

void loop() {
    receive();
    for (uint8_t i = 0; i < SWITCHES; i++) {
        if (switches[i].update()) tap(i);
    }
    updateLeds();
}
