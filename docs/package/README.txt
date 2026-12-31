Pacific Drive VR
================

Motion controls for Pacific Drive in VR, on top of UEVR 1.05 and the
keton/pacific-drive-uevr profile. The mod menu is in Russian.

MADE FOR VALVE STEAM FRAME. This is the only headset the mod has been
tried on. Other headsets and controllers are untested and may not work.

Install
-------
1. Unpack this folder somewhere permanent, not in Downloads.
2. Close the game and SteamVR.
3. Run Install.cmd. It offers to download UEVR from its GitHub page.
4. In Steam open Pacific Drive - Properties - General - Launch options
   and paste the line that the installer shows:
       "<this folder>\Start-VR.cmd" %command%
5. Turn off driving camera assist in the game settings.

UEVR needs .NET 6 Desktop Runtime (x64):
https://dotnet.microsoft.com/download/dotnet/6.0

Play
----
Press Play in Steam. The game starts, VR turns on 10 seconds after its window
appears. If SteamVR is not running, the game stays on the screen and
VR turns on when the headset connects.

Another delay, 30 seconds here:
    "<this folder>\Start-VR.cmd" -delay 30 %command%

Controls
--------
Wheel, key, stalks, gear lever: bring a hand close and hold grip.
Doors: put the hand on the door or point at it, hold grip and move it the way the door goes. Outside: pull to open, push to close. Inside: push to open, pull to close. At the open doorway pull towards yourself to get in.
Get in and out, screens, panels: bumper.
On foot the right hand aims. Mod settings: Insert or both stick clicks.

Update: unpack the new version over the old one, run Install.cmd.
Your settings stay.
Remove: run Uninstall.cmd, clear the launch options.
