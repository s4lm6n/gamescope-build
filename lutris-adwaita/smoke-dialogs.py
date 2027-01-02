"""Exercise installed configuration dialogs at a phone-sized allocation."""
import sys
import time

sys.path[0] = "/usr/games"
from lutris.util.textdomain import bind_text_domain

bind_text_domain(None)
import gi
gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, GLib, Gtk

from lutris.gui.application import LutrisApplication
from lutris.gui.config.preferences_dialog import PreferencesDialog
from lutris.gui.config.runner import RunnerConfigDialog
from lutris.runners.wine import wine
from lutris.startup import init_lutris


def wait_for(predicate, description, timeout=15):
    context = GLib.MainContext.default()
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        while context.pending():
            context.iteration(False)
        if predicate():
            return
        time.sleep(0.01)
    raise AssertionError(description)


app = LutrisApplication()
assert app.register(None)
init_lutris()
parent = Adw.ApplicationWindow(application=app, default_width=360, default_height=640)
parent.present()
wait_for(lambda: parent.get_width() > 0, "Parent did not get an allocation")
assert parent.get_width() <= 370, parent.get_width()

prefs = PreferencesDialog(parent=parent)
prefs.set_application(app)
prefs.present()
wait_for(lambda: prefs.get_width() > 0 and prefs.settings_split.get_collapsed(),
         "Preferences did not collapse at phone width")
assert isinstance(prefs.get_header_bar(), Adw.HeaderBar)
assert prefs.get_width() <= 370, prefs.get_width()
assert prefs.stack.get_visible_child_name() == "prefs-stack"
assert prefs.settings_split.get_show_content(), "Compact settings must start on content"
prefs.settings_sidebar_button.emit("clicked")
wait_for(lambda: not prefs.settings_split.get_show_content(), "Sidebar button did not open settings sections")
prefs.settings_sidebar_button.emit("clicked")
wait_for(prefs.settings_split.get_show_content, "Sidebar button did not return to settings content")
prefs.destroy()

dialog = RunnerConfigDialog(wine(), parent=parent)
dialog.set_application(app)
dialog.present()
wait_for(lambda: dialog.get_width() > 0, "Wine options dialog did not get an allocation")
assert isinstance(dialog.get_header_bar(), Adw.HeaderBar)
assert dialog.get_width() <= 370, dialog.get_width()
assert dialog.save_button.get_visible() and dialog.cancel_button.get_visible()
assert dialog.search_entry.get_visible()
wait_for(lambda: dialog.runner_box._widget_generator is not None,
         "Wine option widgets did not load")
generator = dialog.runner_box.get_widget_generator()
assert "version" in generator.wrappers
assert generator.wrappers["version"].get_orientation() == Gtk.Orientation.VERTICAL
dialog.notebook.set_current_page(1)
assert dialog.notebook.get_current_page() == 1
dialog.destroy()
parent.destroy()
print("Installed Preferences and Wine dialogs passed at 360px portrait width")
