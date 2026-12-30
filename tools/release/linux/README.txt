TorchOfBuilding for Linux - alpha
=================================

An offline build planner and DPS calculator for Torchlight Infinite. The app is the same as on Windows, with the same data.

TorchOfBuilding is a free, fan-made tool. It is not made, endorsed or supported by XD Inc., the developer and
publisher of Torchlight Infinite. Torchlight Infinite, its names and its art belong to XD Inc.

Source code, new versions and bug reports: https://github.com/tlidpscalc/TorchOfBuilding
TorchOfBuilding is free software under the GNU General Public License v3.0 (LICENSE.txt). It comes with Qt, used under the
GNU Lesser General Public License v3 (https://www.qt.io): the libraries in "lib" and "plugins" may be replaced by your own.

Running it
----------
1. Unpack the whole folder anywhere you may write: tar xf TorchOfBuilding-<version>-linux-app-x64.tar.gz
2. Run TorchOfBuilding in it. Nothing has to be installed: it needs a 64-bit desktop with glibc 2.34 or newer (Ubuntu 22.04,
   Debian 12, Fedora 35, SteamOS 3 and anything later) and X11, or XWayland on a Wayland desktop.
   A very small system may lack two things every desktop has: Kerberos (libgssapi-krb5-2) and ca-certificates.

The file named -linux-x64.zip on the releases page is another program: the command-line tob_coverage, for other tools.

Where things are
----------------
Your builds      Documents/TorchOfBuilding in your home folder (Settings > Builds changes it)
Backups          ~/.local/share/TorchOfBuilding/TorchOfBuilding/backups
Settings         ~/.config/TorchOfBuilding/TorchOfBuilding.conf
The game's log   Settings > Game folder: pick the game's folder in your Steam library, usually
                 ~/.local/share/Steam/steamapps/common/Torchlight Infinite

Differences from Windows
------------------------
- A new version comes about 20 minutes later than on Windows. The app updates itself as on Windows, in a folder it may
  write to; anywhere else, Help > Check for updates opens the download page. Your builds and settings are kept.
- torchofbuilding:// links from websites are set up in ~/.local/share/applications/torchofbuilding.desktop each time the
  app starts. Settings > General turns that off.

Problems: Help > Report a bug, or an issue on the GitHub page above. Say which distribution and desktop you use.
