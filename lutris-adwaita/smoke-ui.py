"""Load the real Gtk template with no game database, downloads or runner startup."""
import sys
from pathlib import Path

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gio, GLib, Gtk

source = Path(sys.argv[1]).resolve()
Adw.init()


@Gtk.Template(filename=str(source / "share/lutris/ui/lutris-window.ui"))
class TemplateWindow(Adw.ApplicationWindow):
    __gtype_name__ = "LutrisWindow"
    sidebar_split = Gtk.Template.Child()
    sidebar_button = Gtk.Template.Child()
    header_bar = Gtk.Template.Child()
    search_entry = Gtk.Template.Child()
    games_stack = Gtk.Template.Child()

    @Gtk.Template.Callback()
    def on_hide(self, *_):
        pass

    @Gtk.Template.Callback()
    def on_show(self, *_):
        pass

    @Gtk.Template.Callback()
    def on_search_entry_changed(self, *_):
        pass

    @Gtk.Template.Callback()
    def on_lutris_log_in_label_activate_link(self, *_):
        return True

    @Gtk.Template.Callback()
    def on_login_notification_close_button_clicked(self, *_):
        pass

    @Gtk.Template.Callback()
    def on_version_notification_close_button_clicked(self, *_):
        pass


app = Adw.Application(application_id="net.lutris.AdwaitaSmoke", flags=Gio.ApplicationFlags.NON_UNIQUE)
assert app.register(None)
window = TemplateWindow(application=app)
assert isinstance(window.get_content(), Adw.ToolbarView)
assert isinstance(window.header_bar, Adw.HeaderBar)
assert isinstance(window.sidebar_split, Adw.OverlaySplitView)
assert isinstance(window.search_entry, Gtk.SearchEntry)
assert isinstance(window.games_stack, Gtk.Stack)
assert window.sidebar_button.get_action_name() == "win.show-side-panel"

# Verify the native sidebar action can be activated in the real template.
split = window.sidebar_split
action = Gio.SimpleAction.new_stateful("show-side-panel", None, GLib.Variant("b", True))

def toggle_sidebar(act, value):
    act.set_state(value)
    split.set_show_sidebar(value.get_boolean())

action.connect("change-state", toggle_sidebar)
window.add_action(action)
split.set_collapsed(True)
action.change_state(GLib.Variant("b", False))
assert not split.get_show_sidebar()
action.change_state(GLib.Variant("b", True))
assert split.get_show_sidebar()
split.set_collapsed(False)

# Ensure the breakpoint condition and native CSS load against Sid's libadwaita.
assert Adw.BreakpointCondition.parse("max-width: 650sp") is not None
provider = Gtk.CssProvider()
errors = []
provider.connect("parsing-error", lambda _p, _section, error: errors.append(str(error)))
provider.load_from_path(str(source / "share/lutris/ui/lutris.css"))
assert not errors, errors
window.destroy()
print("Libadwaita template, sidebar action, breakpoint and CSS smoke checks passed")
