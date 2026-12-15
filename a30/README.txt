Perfect Dark - Miyoo A30
========================

Install (spruceOS):

1. Extract the contents of this archive into the A30PORTS folder on your SD card:

       /mnt/SDCARD/Roms/A30PORTS/

   After extracting you should have:

       /mnt/SDCARD/Roms/A30PORTS/Perfect Dark.sh
       /mnt/SDCARD/Roms/A30PORTS/Perfect Dark/pd

2. Put your own Perfect Dark ROM anywhere on the SD card (the game's folder is
   easiest), or as:

       /mnt/SDCARD/Roms/A30PORTS/Perfect Dark/rom.z64

   This build needs Perfect Dark (USA) Rev 1 (version 1.1), SHA-1
   af8788ac4d1a57260eae9c53ffe851fcf2a3319b. Any byte order (.z64, .v64 or
   .n64) is accepted. A rom.z64 in the game's folder is used where it is; other
   ROMs found on the card are checked and copied to data/perfectdark.z64.

3. Launch Perfect Dark from Games -> Ports.

   The first run also writes Imgs/Perfect Dark.png (and .qoi) next to the game
   folder from the title image in your ROM, for the spruceOS menu entry.

Controls:

  D-pad          walk and turn
  A              action, reload. Hold: switch fire mode (or A + B)
  B              fire
  X              next weapon (hold: weapon wheel)
  Y (hold)       aim: the D-pad moves the crosshair
  L1 / R1        strafe
  L2 / R2        look down / up (aiming: crouch / stand)
  SELECT + D-pad N64 D-pad
  START          pause
  MENU (HOME)    game menu

In the menu, up/down pick an entry, left/right change the save slot, A or
START selects, B or MENU closes it.

Menu items:

  RESUME         back to the game
  SAVE STATE     write data/state_NN.sav (left/right changes the slot)
  LOAD STATE     restore a slot, or the AUTO SAVE on the first slot left
  CONTROLS       remap the buttons (saved in data/controls.cfg)
  EXIT GAME      write the resume/auto save and quit

The next start offers RESUME GAME or NEW GAME when an auto save exists. A
power-off (SIGTERM) writes the auto save, and the sleep/idle save writes it
before the device sleeps.

Logs:

  Perfect Dark/data/console.log (the last run), console.1.log / console.2.log.

No game data is included in this package. You need your own ROM.
