#!/usr/bin/env python3
"""Tombol headphone dengan dbus-daemon yang asli: bus.py <test_remote>

Bus tiruan di fake_bus.c ditulis oleh orang yang sama dengan src/remote.c, jadi salah paham yang sama bisa ada di keduanya. Di sini
pesannya melewati dbus-daemon sungguhan dengan aturan izin sistem dan aturan milik BlueZ 5.54, dan yang membacanya pustaka D-Bus yang
sungguhan juga. BlueZ-nya sendiri tetap tiruan: ia meminta dan memanggil seperti media.c dan avrcp.c di sumbernya."""
import getpass, os, shutil, subprocess, sys, tempfile, time

try:
    import dbus, dbus.lowlevel, dbus.mainloop.glib, dbus.service
    from gi.repository import GLib
    if not shutil.which("dbus-daemon"):
        raise ImportError("dbus-daemon")
except ImportError as e:
    print(f"dilewati, tidak ada {e.name or e}: sudo apt install dbus python3-dbus python3-gi. 0 lulus, 0 gagal")
    sys.exit(0)

PLAYER, ADDRESS = "org.mpris.MediaPlayer2.Player", "AA:BB:CC:DD:EE:0F"
folder = tempfile.mkdtemp(prefix="rimakata-dbus-")
place = os.path.join(folder, "bus")
rules = "".join(f'<allow send_interface="{i}"/>' for i in ("org.bluez.MediaPlayer1", "org.freedesktop.DBus.ObjectManager", "org.freedesktop.DBus.Properties", PLAYER))
with open(os.path.join(folder, "bus.conf"), "w") as f:
    f.write(f'''<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig><type>system</type><auth>EXTERNAL</auth><listen>unix:path={place}</listen>
<policy context="default"><allow user="*"/><deny own="*"/><deny send_type="method_call"/><allow send_type="signal"/>
<allow send_requested_reply="true" send_type="method_return"/><allow send_requested_reply="true" send_type="error"/>
<allow receive_type="method_call"/><allow receive_type="method_return"/><allow receive_type="error"/><allow receive_type="signal"/>
<allow send_destination="org.freedesktop.DBus" send_interface="org.freedesktop.DBus"/></policy>
<policy user="{getpass.getuser()}"><allow own="org.bluez"/><allow send_destination="org.bluez"/>{rules}</policy>
<policy context="default"><allow send_destination="org.bluez"/></policy></busconfig>''')

good = bad = 0
def check(x, what):
    global good, bad
    if x: good += 1
    else: bad += 1; print("GAGAL", what)

daemon = subprocess.Popen(["dbus-daemon", "--nofork", "--nopidfile", "--config-file=" + os.path.join(folder, "bus.conf")])
app = None
try:
    for _ in range(100):
        if os.path.exists(place): break
        time.sleep(0.05)
    dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
    bus = dbus.bus.BusConnection("unix:path=" + place)
    name = dbus.service.BusName("org.bluez", bus)
    seen = {"player": None, "status": [], "first": None, "asked": [], "gone": False}

    class Adapter(dbus.service.Object):
        @dbus.service.method("org.bluez.Media1", in_signature="oa{sv}", sender_keyword="who")
        def RegisterPlayer(self, path, properties, who=None):
            seen["player"], seen["first"] = (who, path), dict(properties)
            seen["status"].append(str(properties["PlaybackStatus"]))
            bus.add_signal_receiver(lambda i, changed, old: seen["status"].append(str(changed["PlaybackStatus"])), "PropertiesChanged", "org.freedesktop.DBus.Properties", bus_name=who, path=path, arg0=PLAYER)
            bus.watch_name_owner(who, lambda owner: seen.update(gone=not owner))

    class Headphones(dbus.service.Object):
        linked = False
        @dbus.service.method("org.freedesktop.DBus.Properties", in_signature="ss", out_signature="v")
        def Get(self, interface, what):
            seen["asked"].append((str(interface), str(what)))
            return dbus.Boolean(self.linked)
        @dbus.service.method("org.bluez.Device1", in_signature="s")
        def ConnectProfile(self, uuid):
            seen["asked"].append(str(uuid)); self.linked = True

    adapter, headphones = Adapter(bus, "/org/bluez/hci0"), Headphones(bus, "/org/bluez/hci0/dev_" + ADDRESS.replace(":", "_"))
    turn = GLib.MainContext.default()
    def until(done, seconds=3):
        end = time.time() + seconds
        while not done() and time.time() < end:
            while turn.pending(): turn.iteration(False)
            time.sleep(0.005)
        return done()

    said = open(os.path.join(folder, "said"), "w+")
    app = subprocess.Popen([sys.argv[1], ADDRESS, place], stdin=subprocess.PIPE, stdout=said, stderr=subprocess.STDOUT)
    heard = lambda: open(said.name).read().split()
    check(until(lambda: seen["player"]), "pemutarnya terdaftar")
    first = {str(k): v for k, v in (seen["first"] or {}).items()}
    check(sorted(first) == ["CanControl", "CanGoNext", "CanGoPrevious", "CanPause", "CanPlay", "PlaybackStatus"], f"yang diberitahukan: {sorted(first)}")
    check(all(isinstance(v, dbus.Boolean) and v for k, v in first.items() if k != "PlaybackStatus"), "semuanya bisa")
    check(seen["status"] == ["Paused"], f"awalnya dijeda: {seen['status']}")
    check(until(lambda: len(seen["asked"]) == 2), f"jalur tombolnya dicari lalu diminta: {seen['asked']}")
    check(seen["asked"] == [("org.bluez.MediaControl1", "Connected"), "0000110e-0000-1000-8000-00805f9b34fb"], f"dengan nama yang benar: {seen['asked']}")

    def press(what, reply=False):
        who, path = seen["player"]
        m = dbus.lowlevel.MethodCallMessage(who, path, PLAYER, what)
        if reply: return bus.send_message_with_reply_and_block(m, 2)
        m.set_no_reply(True); bus.send_message(m)

    if seen["player"]:
        for i, (what, word, status) in enumerate([("Play", "play", "Playing"), ("Next", "next", "Playing"), ("Previous", "previous", "Playing"), ("Pause", "pause", "Paused"), ("Play", "play", "Playing"), ("Stop", "pause", "Paused")]):
            press(what)
            check(until(lambda: len(heard()) > i and heard()[i] == word), f"{what}: {heard()}")
            check(until(lambda: seen["status"][-1] == status), f"sesudah {what}: {seen['status']}")
        check(seen["status"] == ["Paused", "Playing", "Paused", "Playing", "Paused"], f"hanya perubahannya: {seen['status']}")
        check(press("Next", True).get_type() == 2, "yang meminta jawaban mendapatnya")
        try: press("Raise", True); check(False, "yang tidak dikenal ditolak")
        except dbus.DBusException as e: check(e.get_dbus_name() == "org.freedesktop.DBus.Error.UnknownMethod", f"ditolak dengan nama yang benar: {e.get_dbus_name()}")
        check(not seen["gone"], "satu kunjungan saja, dari awal sampai akhir")
    app.stdin.close()
    check(until(lambda: app.poll() is not None) and app.returncode == 0, f"berakhir dengan sopan: {app.returncode}")
    check(until(lambda: seen["gone"]), "busnya ditinggalkan")
    if bad: print(open(said.name).read())
finally:
    if app and app.poll() is None: app.kill()
    daemon.terminate(); daemon.wait()
    shutil.rmtree(folder)
print(f"tombol headphone, dbus-daemon asli: {good} lulus, {bad} gagal")
sys.exit(bad != 0)
