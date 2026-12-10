#!/usr/bin/env python3
"""BLE MIDI peripheral for the groovecan RPi3B.

Makes the Pi advertise the standard Bluetooth-LE MIDI GATT service so other BLE
devices (phones, tablets, DAWs, BLE-MIDI apps) CONNECT TO the Pi and exchange MIDI.
Received MIDI is pushed into an ALSA sequencer port that the groovecan core reads
("groovecan in"); MIDI the core emits ("groovecan feedback") is sent back out over
BLE to the connected central.

Role: GATT server / peripheral (the connectable endpoint). Hardware BLE controllers
that are themselves peripherals won't connect to this - they need a central; see the
README for that variant.

Stack: BlueZ over D-Bus (GattManager1 + LEAdvertisingManager1 + a NoInputNoOutput
agent for just-works pairing) and python-rtmidi for the ALSA bridge. No external
network. SysEx is not forwarded (dropped) in this version.

Spec: MIDI service 03B80E5A-EDE8-4B33-A751-6CE34EC4C700,
      characteristic  7772E5DB-3868-4112-A1A9-F2669D106BF3 (read/write-no-rsp/notify).
"""

import struct
import re
import subprocess
import sys
import time

import dbus
import dbus.mainloop.glib
import dbus.service
from gi.repository import GLib

import rtmidi

# ---- D-Bus / BlueZ names -------------------------------------------------
BLUEZ = 'org.bluez'
OM_IFACE = 'org.freedesktop.DBus.ObjectManager'
PROP_IFACE = 'org.freedesktop.DBus.Properties'
ADAPTER_IFACE = 'org.bluez.Adapter1'
GATT_MANAGER_IFACE = 'org.bluez.GattManager1'
GATT_SERVICE_IFACE = 'org.bluez.GattService1'
GATT_CHRC_IFACE = 'org.bluez.GattCharacteristic1'
LE_ADV_MANAGER_IFACE = 'org.bluez.LEAdvertisingManager1'
LE_ADV_IFACE = 'org.bluez.LEAdvertisement1'
AGENT_MANAGER_IFACE = 'org.bluez.AgentManager1'
AGENT_IFACE = 'org.bluez.Agent1'

MIDI_SERVICE_UUID = '03b80e5a-ede8-4b33-a751-6ce34ec4c700'
MIDI_CHRC_UUID = '7772e5db-3868-4112-a1a9-f2669d106bf3'

APP_PATH = '/com/groovecan/blemidi'
ADV_PATH = APP_PATH + '/advertisement0'
AGENT_PATH = APP_PATH + '/agent'
LOCAL_NAME = 'groovecan'

# ALSA port names the groovecan core exposes (see core/src/MidiControl.cpp).
CORE_IN = ('groovecan', 'groovecan in')           # core reads from here  <- we write
CORE_FEEDBACK = ('groovecan', 'groovecan feedback')  # core writes here     -> we read


# ==== BLE MIDI packet <-> MIDI message ====================================
def parse_ble_midi(data):
    """Decode a BLE-MIDI packet into a list of raw MIDI messages (bytes).

    Layout: header(0x80|tsHi) then, per message, a timestamp byte(0x80|tsLo)
    followed by the MIDI bytes (status may be omitted under running status).
    Timestamps are discarded; SysEx is skipped.
    """
    msgs = []
    n = len(data)
    if n < 2:
        return msgs
    i = 1                      # skip the header byte
    status = 0
    while i < n:
        if data[i] & 0x80:     # a timestamp byte precedes each message
            i += 1
            if i >= n:
                break
        b = data[i]
        if b & 0x80:           # explicit status byte
            status = b
            i += 1
        if status == 0:        # garbage before any status
            i += 1
            continue
        hi = status & 0xF0
        if hi in (0x80, 0x90, 0xA0, 0xB0, 0xE0):      # 2 data bytes
            if i + 1 < n:
                msgs.append(bytes([status, data[i] & 0x7F, data[i + 1] & 0x7F]))
                i += 2
            else:
                break
        elif hi in (0xC0, 0xD0):                       # 1 data byte
            if i < n:
                msgs.append(bytes([status, data[i] & 0x7F]))
                i += 1
            else:
                break
        elif status >= 0xF8:                           # system real-time (1 byte)
            msgs.append(bytes([status]))
        else:                                          # system common / sysex: skip
            i += 1
    return msgs


def encode_ble_midi(msg):
    """Wrap one raw MIDI message in a single-message BLE-MIDI packet."""
    ts = int(time.monotonic() * 1000) & 0x1FFF
    header = 0x80 | ((ts >> 7) & 0x3F)
    tslow = 0x80 | (ts & 0x7F)
    return bytes([header, tslow]) + bytes(msg)


def seq_ports():
    """The ALSA sequencer's ports: (client name, port name) -> "client:port".

    By whole names: aconnect itself takes the first client whose name merely starts with the
    one given, so "groovecan" found the mixer ("groovecan mixer") and not the core.
    """
    ports = {}
    client = name = None
    for line in subprocess.run(['aconnect', '-l'], capture_output=True, text=True).stdout.splitlines():
        m = re.match(r"client (\d+): '(.*?)\s*' \[", line)
        if m:
            client, name = m.groups()
            continue
        m = re.match(r"\s+(\d+) '(.*?)\s*'$", line)
        if m and client:
            ports.setdefault((name, m.group(2)), f'{client}:{m.group(1)}')
    return ports


# ==== ALSA bridge via python-rtmidi =======================================
class AlsaBridge:
    """Two virtual ALSA-seq ports: one we write (BLE->core), one we read (core->BLE)."""

    def __init__(self, on_from_core):
        self.out = rtmidi.MidiOut(rtapi=rtmidi.API_LINUX_ALSA, name='BLE-MIDI')
        self.out.open_virtual_port('to synth')        # core subscribes to this
        self.inp = rtmidi.MidiIn(rtapi=rtmidi.API_LINUX_ALSA, name='BLE-MIDI')
        self.inp.open_virtual_port('from synth')       # core (feedback) writes here
        self.inp.ignore_types(sysex=True, timing=False, active_sense=False)
        self.inp.set_callback(lambda ev, _=None: on_from_core(ev[0]))

    def to_core(self, msg):
        self.out.send_message(list(msg))

    def autoconnect(self):
        """Wire our ports to the core's ports (best-effort; harmless if absent)."""
        ports = seq_ports()
        for src, dst in ((('BLE-MIDI', 'to synth'), CORE_IN),
                         (CORE_FEEDBACK, ('BLE-MIDI', 'from synth'))):
            if src in ports and dst in ports:
                subprocess.run(['aconnect', ports[src], ports[dst]],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


# ==== GATT objects ========================================================
class Application(dbus.service.Object):
    def __init__(self, bus):
        self.path = APP_PATH
        self.services = []
        super().__init__(bus, self.path)

    def get_path(self):
        return dbus.ObjectPath(self.path)

    def add_service(self, service):
        self.services.append(service)

    @dbus.service.method(OM_IFACE, out_signature='a{oa{sa{sv}}}')
    def GetManagedObjects(self):
        out = {}
        for s in self.services:
            out[s.get_path()] = s.get_properties()
            for c in s.characteristics:
                out[c.get_path()] = c.get_properties()
        return out


class MidiService(dbus.service.Object):
    def __init__(self, bus, index):
        self.path = f'{APP_PATH}/service{index}'
        self.bus = bus
        self.characteristics = []
        super().__init__(bus, self.path)

    def get_path(self):
        return dbus.ObjectPath(self.path)

    def add_characteristic(self, chrc):
        self.characteristics.append(chrc)

    def get_properties(self):
        return {GATT_SERVICE_IFACE: {
            'UUID': MIDI_SERVICE_UUID,
            'Primary': dbus.Boolean(True),
            'Characteristics': dbus.Array(
                [c.get_path() for c in self.characteristics], signature='o'),
        }}


class MidiCharacteristic(dbus.service.Object):
    def __init__(self, bus, index, service, bridge):
        self.path = f'{service.path}/char{index}'
        self.bus = bus
        self.service = service
        self.bridge = bridge
        self.notifying = False
        super().__init__(bus, self.path)

    def get_path(self):
        return dbus.ObjectPath(self.path)

    def get_properties(self):
        return {GATT_CHRC_IFACE: {
            'Service': self.service.get_path(),
            'UUID': MIDI_CHRC_UUID,
            'Flags': dbus.Array(['read', 'write-without-response', 'notify'],
                                signature='s'),
        }}

    # BLE-MIDI requires the characteristic be readable (returns empty).
    @dbus.service.method(GATT_CHRC_IFACE, in_signature='a{sv}', out_signature='ay')
    def ReadValue(self, options):
        return dbus.Array([], signature='y')

    # Central -> Pi: parse and push to the core.
    @dbus.service.method(GATT_CHRC_IFACE, in_signature='aya{sv}')
    def WriteValue(self, value, options):
        for msg in parse_ble_midi(bytes(value)):
            self.bridge.to_core(msg)

    @dbus.service.method(GATT_CHRC_IFACE)
    def StartNotify(self):
        self.notifying = True

    @dbus.service.method(GATT_CHRC_IFACE)
    def StopNotify(self):
        self.notifying = False

    # Pi -> central: emitted as a PropertiesChanged on Value (GLib thread).
    def send(self, packet):
        if not self.notifying:
            return
        self.PropertiesChanged(
            GATT_CHRC_IFACE,
            {'Value': dbus.Array([dbus.Byte(b) for b in packet], signature='y')},
            [])

    @dbus.service.signal(PROP_IFACE, signature='sa{sv}as')
    def PropertiesChanged(self, interface, changed, invalidated):
        pass


class Advertisement(dbus.service.Object):
    def __init__(self, bus):
        self.path = ADV_PATH
        super().__init__(bus, self.path)

    @dbus.service.method(PROP_IFACE, in_signature='ss', out_signature='v')
    def Get(self, interface, prop):
        return self.get_properties()[interface][prop]

    @dbus.service.method(PROP_IFACE, in_signature='s', out_signature='a{sv}')
    def GetAll(self, interface):
        return self.get_properties()[interface]

    def get_properties(self):
        return {LE_ADV_IFACE: {
            'Type': 'peripheral',
            'ServiceUUIDs': dbus.Array([MIDI_SERVICE_UUID], signature='s'),
            'LocalName': dbus.String(LOCAL_NAME),
            'Includes': dbus.Array(['tx-power'], signature='s'),
        }}

    @dbus.service.method(LE_ADV_IFACE)
    def Release(self):
        pass


class Agent(dbus.service.Object):
    """NoInputNoOutput agent: accept just-works pairing automatically."""

    @dbus.service.method(AGENT_IFACE, in_signature='o', out_signature='s')
    def RequestPinCode(self, device):
        return '0000'

    @dbus.service.method(AGENT_IFACE, in_signature='o', out_signature='u')
    def RequestPasskey(self, device):
        return dbus.UInt32(0)

    @dbus.service.method(AGENT_IFACE, in_signature='ou')
    def RequestConfirmation(self, device, passkey):
        return

    @dbus.service.method(AGENT_IFACE, in_signature='o')
    def RequestAuthorization(self, device):
        return

    @dbus.service.method(AGENT_IFACE, in_signature='os')
    def AuthorizeService(self, device, uuid):
        return

    @dbus.service.method(AGENT_IFACE)
    def Cancel(self):
        return

    @dbus.service.method(AGENT_IFACE)
    def Release(self):
        return


# ==== wiring ==============================================================
def find_adapter(bus):
    om = dbus.Interface(bus.get_object(BLUEZ, '/'), OM_IFACE)
    for path, ifaces in om.GetManagedObjects().items():
        if GATT_MANAGER_IFACE in ifaces and LE_ADV_MANAGER_IFACE in ifaces:
            return path
    return None


def main():
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.SystemBus()

    adapter = find_adapter(bus)
    if not adapter:
        sys.exit('ble-midi: no BLE adapter with GattManager1 - is bluetooth up?')

    props = dbus.Interface(bus.get_object(BLUEZ, adapter), PROP_IFACE)
    props.Set(ADAPTER_IFACE, 'Powered', dbus.Boolean(True))
    props.Set(ADAPTER_IFACE, 'Alias', dbus.String(LOCAL_NAME))
    props.Set(ADAPTER_IFACE, 'Pairable', dbus.Boolean(True))
    props.Set(ADAPTER_IFACE, 'Discoverable', dbus.Boolean(True))
    props.Set(ADAPTER_IFACE, 'DiscoverableTimeout', dbus.UInt32(0))

    chrc_holder = {}

    def from_core(msg):
        # rtmidi (other thread) -> marshal the notify onto the GLib loop
        packet = encode_ble_midi(msg)
        GLib.idle_add(lambda: (chrc_holder['c'].send(packet), False)[1])

    bridge = AlsaBridge(from_core)

    app = Application(bus)
    service = MidiService(bus, 0)
    chrc = MidiCharacteristic(bus, 0, service, bridge)
    chrc_holder['c'] = chrc
    service.add_characteristic(chrc)
    app.add_service(service)

    # just-works pairing agent
    agent = Agent(bus, AGENT_PATH)
    agent_mgr = dbus.Interface(bus.get_object(BLUEZ, '/org/bluez'), AGENT_MANAGER_IFACE)
    agent_mgr.RegisterAgent(AGENT_PATH, 'NoInputNoOutput')
    agent_mgr.RequestDefaultAgent(AGENT_PATH)

    gatt_mgr = dbus.Interface(bus.get_object(BLUEZ, adapter), GATT_MANAGER_IFACE)
    adv_mgr = dbus.Interface(bus.get_object(BLUEZ, adapter), LE_ADV_MANAGER_IFACE)
    adv = Advertisement(bus)

    loop = GLib.MainLoop()

    def ok(what):
        return lambda: print(f'ble-midi: {what} registered', flush=True)

    def fail(what):
        return lambda e: sys.exit(f'ble-midi: {what} failed: {e}')

    gatt_mgr.RegisterApplication(app.get_path(), {},
                                 reply_handler=ok('gatt app'),
                                 error_handler=fail('gatt app'))
    adv_mgr.RegisterAdvertisement(adv.path, {},
                                  reply_handler=ok('advertisement'),
                                  error_handler=fail('advertisement'))

    # Hook our ALSA ports to the core's, now and whenever it (re)appears.
    bridge.autoconnect()
    GLib.timeout_add_seconds(5, lambda: (bridge.autoconnect(), True)[1])

    print(f'ble-midi: advertising "{LOCAL_NAME}" as a BLE-MIDI peripheral', flush=True)
    try:
        loop.run()
    except KeyboardInterrupt:
        loop.quit()


if __name__ == '__main__':
    main()
