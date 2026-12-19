#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Linux desktop tape cutter. The same .oxt files work with tools/tape.py."""
from array import array
from datetime import datetime
import json
from pathlib import Path
import subprocess
import sys
from threading import Thread

import gi
gi.require_version("Gtk", "4.0")
from gi.repository import GLib, Gtk

import tape


class Studio(Gtk.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="OXIDE · Tape Studio", default_width=620)
        self.source = self.path = self.player = None
        self.audio = b""
        self.busy = False
        self.connect("close-request", self.close_window)
        self.box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=14,
                           margin_start=22, margin_end=22, margin_top=20, margin_bottom=20)
        self.set_child(self.box)
        self.box.append(Gtk.Label(label="OXIDE    /    TAPE STUDIO", xalign=0, css_classes=["title-2"]))
        self.name = Gtk.Label(label="Open a song, video or tape, or record the default input.",
                              xalign=0, wrap=True, max_width_chars=58, hexpand=True)
        self.row(self.button("Open…", self.choose), self.button("Get tape from FM-1", self.receive), self.name)
        self.start = Gtk.SpinButton.new_with_range(0, 86400, 0.1)
        self.length = Gtk.SpinButton.new_with_range(1, 16, 0.1)
        self.length.set_value(7)
        self.cut = self.button("Cut loop", lambda _: self.capture(False))
        self.cut.set_sensitive(False)
        self.row(Gtk.Label(label="Start (s)"), self.start, Gtk.Label(label="Length (s)"), self.length, self.cut)
        self.inputs = {"default": "Default audio input"}
        try:
            sources = subprocess.check_output(["pactl", "-f", "json", "list", "sources"], timeout=2)
            for s in json.loads(sources):
                self.inputs[s["name"]] = s["description"]
        except (OSError, ValueError, subprocess.SubprocessError):
            pass
        self.input = Gtk.DropDown.new_from_strings(list(self.inputs.values()))
        self.input.set_hexpand(True)
        self.row(self.input, self.button("●  Record input", lambda _: self.capture(True), "destructive-action"))
        self.wave = Gtk.DrawingArea(content_height=116, hexpand=True)
        self.wave.set_draw_func(self.draw_tape)
        self.box.append(self.wave)
        self.take = Gtk.Label(label="1–8 s  ·  Normal     /     Over 8 s  ·  LP", xalign=0)
        self.box.append(self.take)
        self.controls = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=12, sensitive=False)
        self.box.append(self.controls)
        self.row(self.button("Listen to cut", self.listen), self.button("Stop", self.stop), parent=self.controls)
        self.target = Gtk.DropDown.new_from_strings(["Choose tape…", "Tape A", "Tape B", "FM-1 selection (legacy)"])
        self.send_button = self.button("Send via USB", self.transfer, "suggested-action")
        self.send_button.set_sensitive(False)
        self.target.connect("notify::selected", self.destination_changed)
        self.row(Gtk.Label(label="Replace"), self.target, self.send_button, parent=self.controls)
        self.controls.append(Gtk.Separator())
        self.controls.append(Gtk.Label(label="Local preview  ·  1 min life, wear 50  ·  Set FM-1 controls on the unit",
                                       xalign=0, css_classes=["dim-label"]))
        self.options = [Gtk.DropDown.new_from_strings([s.upper() for s in choices])
                        for choices in (tape.STOCKS, tape.PATTERNS, tape.CURVES)]
        self.row(*self.options, self.button("Render & play 60 s", self.render), parent=self.controls)
        self.status = Gtk.Label(label="Get reads the deck selected on the FM-1. Choose a destination here before sending.", xalign=0, wrap=True,
                                max_width_chars=65, selectable=True)
        self.box.append(self.status)

    def row(self, *children, parent=None):
        row = Gtk.Box(spacing=10)
        for child in children:
            row.append(child)
        (parent or self.box).append(row)

    @staticmethod
    def button(label, callback, style=None):
        b = Gtk.Button(label=label, hexpand=True)
        if style:
            b.add_css_class(style)
        b.connect("clicked", callback)
        return b

    def run_job(self, message, work, done):
        self.stop()
        self.busy = True
        self.box.set_sensitive(False)
        self.status.set_text(message)

        def finish(result, error):
            self.busy = False
            self.box.set_sensitive(True)
            if error:
                self.status.set_text(error)
            else:
                done(result)

        def run():
            try:
                result = work()
            except (Exception, SystemExit) as exc:
                GLib.idle_add(finish, None, str(exc) or "Operation failed")
            else:
                GLib.idle_add(finish, result, None)

        Thread(target=run, daemon=True).start()

    def choose(self, _):
        def selected(dialog, result):
            try:
                file = dialog.open_finish(result)
            except GLib.Error:
                return
            if not file.get_path():
                self.status.set_text("Choose a local file.")
                return
            self.source = Path(file.get_path())
            self.name.set_text(self.source.name)
            self.start.set_value(0)
            self.cut.set_sensitive(self.source.suffix.lower() != ".oxt")
            self.capture(False)

        Gtk.FileDialog(title="Choose audio, video or an OXIDE tape").open(self, None, selected)

    def capture(self, mic):
        length, start, source = self.length.get_value(), self.start.get_value(), self.source
        device = list(self.inputs)[self.input.get_selected()] if mic else None
        self.controls.set_sensitive(False)

        def make():
            if not mic and source.suffix.lower() == ".oxt":
                audio = source.read_bytes()
                tape.duration(audio)
                return source, audio
            audio = tape.prepare(tape.decode(source, start, length, device), length)
            path = tape.ROOT / "out/takes" / datetime.now().strftime("take-%Y%m%d-%H%M%S-%f.oxt")
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("xb") as f:
                f.write(audio)
            return path, audio

        self.run_job(f"Recording {length:g} seconds…" if mic else "Cutting loop…", make, self.ready)

    def ready(self, result):
        self.path, self.audio = result
        self.target.set_selected(0)
        self.wave.queue_draw()
        self.controls.set_sensitive(True)
        speed = "LP" if self.audio[:4] == b"OXT2" else "Normal"
        self.take.set_text(f"{tape.duration(self.audio):.2f} s   /   {speed}   /   {self.path.name}")
        self.status.set_text(str(self.path))

    def receive(self, _):
        def progress(percent):
            GLib.idle_add(self.status.set_text, f"Reading selected tape…  {percent}%")

        def make():
            path = tape.ROOT / "out/takes" / datetime.now().strftime("oxide-%Y%m%d-%H%M%S-%f.oxt")
            return path, tape.receive(path, progress=progress)

        self.run_job("Looking for OXIDE on USB…", make, self.ready)

    def draw_tape(self, _, cr, width, height):
        cr.set_source_rgb(0.07, 0.08, 0.10)
        cr.paint()
        cr.set_source_rgb(1, 0.67, 0.28)
        cr.rectangle(0, height // 2, width, 1)
        if self.audio:
            samples = array("h", self.audio[4:])
            if sys.byteorder != "little":
                samples.byteswap()
            for x in range(0, width, 3):
                a, b = x * len(samples) // width, (x + 3) * len(samples) // width
                h = max(map(abs, samples[a:b]), default=0) * height / 44000
                cr.rectangle(x, height / 2 - h, 2, h * 2)
        cr.fill()

    def stop(self, *_):
        if self.player and self.player.poll() is None:
            self.player.terminate()
        self.player = None

    def close_window(self, *_):
        if self.busy:
            return True
        self.stop()
        return False

    def play(self, *args):
        self.stop()
        try:
            self.player = subprocess.Popen(["ffplay", "-v", "error", "-nodisp", "-autoexit", *args])
        except OSError as exc:
            self.status.set_text(str(exc))

    def listen(self, _):
        args = ["-f", "s16le", "-ar", "11025", "-ch_layout", "mono", "-skip_initial_bytes", "4"]
        if self.audio[:4] == b"OXT2":
            args += ["-af", "aresample=22050,asetrate=11025"]
        self.play(*args, self.path)

    def destination_changed(self, *_):
        index = self.target.get_selected()
        self.send_button.set_sensitive(index != 0)
        self.send_button.set_label(("Send via USB", "Send to A", "Send to B", "Send to selected tape")[index])
        if index == 3:
            self.status.set_text("Select A or B with GLO + PLAY on the FM-1. Sending replaces that tape.")
        elif index:
            self.status.set_text(f"USB will replace tape {'AB'[index - 1]} only.")

    def transfer(self, _):
        index = self.target.get_selected()
        if not index:
            return
        deck = (None, "A", "B", None)[index]
        target = f"tape {deck}" if deck else "selected tape"

        def progress(percent):
            GLib.idle_add(self.status.set_text, f"Sending to {target}…  {percent}%")

        self.run_job(f"Looking for OXIDE on USB · {target}…",
                     lambda: tape.send(self.audio, progress=progress, deck=deck),
                     lambda _: self.status.set_text(f"Playing on FM-1 · {target} · MANUAL · REC OFF · ECHO OFF"))

    def render(self, _):
        settings = [d.get_selected_item().get_string().lower() for d in self.options]
        path = tape.ROOT / "out/takes" / datetime.now().strftime("preview-%Y%m%d-%H%M%S-%f.wav")
        path.parent.mkdir(parents=True, exist_ok=True)

        def ready(_):
            self.status.set_text(str(path))
            self.play(path)

        self.run_job("Rendering one minute of wear…", lambda: tape.preview(self.path, path, 60, *settings, 1, 50), ready)


if __name__ == "__main__":
    app = Gtk.Application(application_id="org.fm1oxide.TapeStudio")
    app.connect("activate", lambda a: (a.get_active_window() or Studio(a)).present())
    app.run()
