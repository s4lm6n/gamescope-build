"""Exercise the installed Lutris application's GApplication lifecycle."""
import sys

# The installed launcher starts in /usr/games; Lutris uses sys.path[0]
# to locate its data files. Match the launcher without changing the app.
sys.path[0] = "/usr/games"

from lutris.util.textdomain import bind_text_domain

bind_text_domain(None)
from lutris.gui.application import LutrisApplication


class StartupSmoke(LutrisApplication):
    # Avoid game library migration, hardware checks, downloads, and runner
    # startup. Inherit the production do_startup and do_shutdown unchanged.
    command_line_seen = False

    def do_command_line(self, _command_line):
        self.command_line_seen = self.lookup_action("quit") is not None
        return 0


app = StartupSmoke()
shutdown_seen = []
app.connect_after("shutdown", lambda _app: shutdown_seen.append(True))
assert app.run(["lutris-startup-smoke"]) == 0
assert app.command_line_seen, "Lutris startup did not install the quit action"
assert shutdown_seen, "Lutris shutdown did not run"
print("Installed Lutris GApplication startup and shutdown passed")
