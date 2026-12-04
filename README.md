# FreeMS: 3rd-Party Filament RFID Support for Bambu's AMS

<div align="center">
<img align="center" src="media/logo+text.png" width="50%">

FreeMS (Free Material System) is an open-source hardware+software solution for adding automatic 3rd-party RFID filament detection to a Bambu AMS, mimicking the way Bambu spools are auto-detected during loading.

<a href="https://www.youtube.com/watch?v=UBsNok1w9Aw"><img align="center" src="media/yt-preview.png"></a>

</div>

**This project is an active work in progress.** Everything is subject to change based on active testing results, but the core functionality is reliable enough to deserve a Beta release, and I don't anticipate the hardware requirements/design will change significantly.

## How it Works
4 PN532 RFID readers are connected to an ESP32 board and mounted next to each slot in the AMS. A combination of NFC-absorbing ferrite sheets plus aluminum foil ensure each reader can only read NFC tags on one side, so each is dedicated to reading one specific slot. 

When a NFC tag containing filament data moves past a reader (typically during the filament load process), the ESP sends a POST request with the normalized filament data and printer/slot identifiers to a locally-hosted QRSpool server. That server translates the filament data into a filament profile code that Bambu printers understands and sends it to the target printer via MQTT communication, exactly like the slicer does. 

## Bill of Materials

### Software

- [ESPHome Device Builder](https://esphome.io/install/) (version 2026.11.0 or later)
- [QRSpool server](https://github.com/Aptimex/QRSpool#quick-start)

### Hardware

*Disclaimer:* Amazon affiliate links are below. The Amazon products were selected to try to minimize total one-time purchase cost rather than per-component cost. But for the AliExpress links (not affiliate), I recommend sticking with those exact items since they're specialty components that may have hit-or-miss quality control or shipment packaging from other sellers.

- 1x [ESP32 D1 Mini](https://amzn.to/4xMgVtE) (may work with 8266 variants, but untested), plus a short USB cable to power it
- 4x [PN532 NFC modules](https://amzn.to/4d0kTGE)
- 1x [FreeMS Breakout v1 PCB board](https://oshpark.com/shared_projects/SdKiWVlR) 
  - You get a minimum batch of three when ordering from OSHPark; you can also download the Gerber files in the `PCB/` folder here and get the board made at any other PCB manufacturer
- 1x [NFC ferrite sheet](https://www.aliexpress.us/item/3256802588265596.html) (thicker is better, the 200x300x0.2mm sheets are good)
- 56x [right-angle slimline* male pin headers](https://amzn.to/4gUHQMu) (\*see the "Header Variants" section below for a description of what "slimline" means)
- 24x [30cm female-to-female jumpers](https://amzn.to/4A236J3) (shorter lengths won't work)
- 4x [10kΩ resistors](https://amzn.to/4Ag4FDs) (used as pull-ups)
- Some basic [kitchen aluminum foil](https://amzn.to/3UFjjUq)
- [Clear adhesive tape](https://amzn.to/4iRPmuc)

(Optional, but recommended) parts for wireless power:
- 1x [5v 2A wireless transmitter and receiver coil pair](https://www.aliexpress.us/item/2255800984743681.html)
  - You only really need about 0.5A output, so 1A versions of these might work, but I prefer the extra overhead (for minimal extra cost) since these can lose a lot of power output from even slight coil misalignments. 
  - You'll want to supply the max input voltage that the transmitter can handle (12v for the above one). A 5v input, even at 2A, will NOT produce enough 5v output Amps to be functional.
- 1x [12v 2A AC adapter with barrel-to-wire adapter](https://amzn.to/46MCmPe)
- 1x [USB-A female breakout board](https://link.amazon/B0cR8i6wg)
- 12x [8mmx2mm circular magnets](https://amzn.to/4cud1wX)
  - Other diameters can be used via the Customizer, but I wouldn't go smaller than 6mm for fear of the magnet strength being too weak

You will also need basic soldering equipment (iron and solder) to assemble everything, plus some basic [flush-cut pliers](https://amzn.to/4zZN5mN) for trimming metal headers.

Separate from the build, you'll need some [NTAG215](https://link.amazon/B046phdZZ) or [NTAG216](https://link.amazon/B0bEE8Taz) RFID tags, enough for 2 tags per spool. I recommend the round sticker version of the 215 tags as the most cost-effective option when bought in bulk, but 216 tags might be better future-proof option due to their larger storage capacity.


### Pin Header Variants

I can't find a proper term for the two different types of male 90-degree pin headers, so here are pictures of the difference. What I'm calling "slimline" headers have the plastic spacer on the long end of the pin, significantly minimizing how much the header sticks up from the board when the short pins are soldered:

![Slimline headers](media/slimline-headers.png)

As opposed to these ones, which have the plastic spacers on the short end of the pin and will stick out further from the board when the short pins are soldered:

![Non-slimline headers](media/common-headers.png)

Note that the metal parts of these different header types have different lengths, you can't convert one to the other by just taking off the plastic spacer and putting it on the other end. 

When buying online, many listings seem to just use a generic image that doesn't always match the type they're actually selling. I recommend checking for reviewer images if you can to verify which type you're buying. The ones linked above are the exact ones I bought.

The 32 (4x 8-wide) headers soldered to the PN532 boards work best if they are slimline, and the ones that come with the board probably are not; the 24 (4x 6-wide) ones soldered to the custom breakout board can be either type.

## Server Setup
I strongly recommend setting up the [QRSpool server](https://github.com/Aptimex/QRSpool#quick-start) (v0.8.0 or later) while waiting for all your hardware to ship. You can start with the easy HTTP-only setup if you just want to test things out before really committing to this project, but I recommend following the [HTTPS guide](https://github.com/Aptimex/QRSpool/blob/main/bambu-server/HTTPS.md) if/when you plan to keep using it. You can also get a head-start on [writing NFC tags](#writing-tags) if you already have some.

Once the server can successfully communicate with your printer, you'll need the server's IP/hostname and the authentication username+password you configured for it for a later step.

## Hardware Assembly
This is not necessarily the best assembly procedure, but it's one that works. Feel free to modify and experiment if you know what you're doing.

### PN532 SPI Mode
Use the DIP switches on all four PN532 modules to put them in SPI mode:
- DIP 1: Down
- DIP 2: Up

![DIP SPI positions](media/dip-spi.png)

### ESP32

Solder the longest header pins that came with your ESP32 board to the two center rows like this. You do NOT need to solder the female headers to the outside rows like I did in this picture.

![Soldered ESP32 headers](media/esp32-headers.png)


### Custom Board

Get two short-pin female headers that came with your ESP32. Align the pins with the two inner hole rows. Use the flush-cut pliers to cut off the excess poking out the other side. Then solder in place in the orientation shown here:

![PCB headers orientation](media/pcb-headers.png)

(Alternatively, solder the long pins on your ESP board directly to these holes, but that will make it harder to solder the header pins later)

Solder the four 10kΩ resistors into the labeled R1-R4 slots. I had 1/2W resistors on hand, but the common smaller 1/4W ones will work fine and probably fit better.

Break apart four sets of 6-wide 90-degree pin headers. Solder them to the labeled J1-J4 slots, with the long pins all facing outward. You may need to slightly angle these to avoid contact with the female header pins+solder. 

(*ignore the connected jumper wires in this pic, that's the next step*)

![Angled PCB headers](media/angled-headers.png)

Connect the long male headers on the ESP32 board to the female headers on the breakout PCB. Attach the four sets of 6 female-to-female 30cm jumper cables to the headers on the PCB. 

![Assembled ESP32 and PCB](media/assembled-esp32-pcb.png)

![Assembled ESP32 and PCB](media/assembled-esp32-pcb-side.png)

### PN532

Use the clippers to break off four sets of 8-wide slimline headers. Align the short side of each inside the PN532 holes and cut off the excess poking out the other side. You won't be able to get it perfectly flush, but the closer the better. 

![Trim headers](media/flush-cut.jpg)

Once trimmed, solder each header to its PN532 board in that same orientation. Note that the bottom IRQ and RST0 pins are not actually used, just the top 6. But since that could change in a future revision, best to just solder a full 8 headers while you're here. 

Connect each set of jumper cables coming off the PCB header to the PN532 modules. 

IMPORTANT: the ground hole in the J1-J4 headers is the square hole, closest to the outer edge of the board. These header pin hole layouts are mirrored across the horizontal center of the board, in the same order as the top 6 pins on the PN532 module, to facilitate the required trace routing. TRIPLE-CHECK that you connect these wires correctly for each PN532 or you could fry your boards.

![PCB Header Pins](media/pcb-header-layout.png)

At this point you can optionally skip ahead to the [Flashing the ESP32](#flashing-the-esp32) section to verify that you got all your wiring and soldering correct and that NFC tags are detected and read as expected, then come back to continue the rest of the assembly. 

### RFID Ferrite Sheets

Cut 8 60x60mm squares from your RFID ferrite sheet, two for each board. Err on the side of slightly smaller, they need to fit in a 61x61mm frame. Ensure each square is free from any internal cuts, tears, or major creases, as these will negate their RFID-absorbing properties. 

Remove the adhesive backing from one square and attach it to the exposed grey side of another square (facing the same direction). Repeat until you have 4 double-thick squares. Do NOT remove the adhesive backing from the back square.

Cut 4 50x50mm squares of aluminum foil. Tape each aluminum square into the center of one of the doubled-up ferrite squares (grey side). I recommend ensuring all four corners of the aluminum foil are taped down (which I did not do in this pic) to avoid snags in the future.

![Ferrite and Aluminum Square](media/ferrite+foil.png)

### Recommended: Wireless Power

The ESP and PN352 boards need to be inside the AMS to function, but require a 5V power source connected to the ESP. The AMS is designed to be an air-tight container to keep your filament dry, and (as far as I know) doesn't have any easy way to tap 5V power from its own power input. If you want to avoid cutting a hole for your own power cable, you can use wireless power instead.

Identify which coil is the transmitter and which is the receiver. The transmitter will have the loose red+black wires connected to the "IN" side of its board; the receiver will have those wires connected to the "OUT" side of its board (or the unlabeled side that doesn't say IN).

![Transmitter IN](media/transmitter-in.png)

Strip a little more insulation off the transmitter's input wires and connect them to the barrel-to-wire adapter on your 12v power adapter, red to `+` and black to `-`. 

![Barrel Adapter Wires](media/barrel-wires.png)

[Customize, print and assemble the coil mount model here](https://makerworld.com/en/models/3422280-customizable-magnetic-wireless-power-mount).

At this point I strongly recommend using a multimeter to test the output voltage of the receiver. Plug in the 12v power and align the two coils together using that mount. Verify that you're getting 5v (+- 0.2v) out of the receiver's red+black wires.

Solder the output wires on the receiver to a USB-A female breakout board (red to `VCC`/`VBUS` and black to `GND`). If you have a ESP32 unit with a USB-C input, you can alternatively use a USB-C female breakout board. Use a short USB cable to connect the USB output to the ESP32.

![Wireless power installed at the end](media/wireless-power.png)

### Mounts

Printable mounts for the AMS 2 Pro are available here: https://makerworld.com/en/models/3728790-freems-3rd-party-filament-rfid-for-ams-2-pro

3D print the mounts and cable clips. I strongly recommend using a heat-resistant filament like PETG, ABS, or ASA. PLA will **definitely** deform if you ever use the heated drying function. Currently mounts are only available for the AMS 2 Pro (not the original AMS). 

## Flashing the ESP32

Tip: If you already got everything wired together and installed inside the AMS, you can separate the ESP board from the custom PCB board (leaving it and PN532 modules behind in the AMS) and flash the ESP by itself at your computer; it doesn't need to be connected to those for flashing.

### ESPHome Intro

The ESP32 needs to be programmed using ESPHome. https://esphome.io/install/ provides server and desktop versions of the device builder. The Desktop versions are the easiest to get setup with with for new users, but the user interface should be the same for both versions.

**CRITICAL:** This project requires ESPHome version 2026.11.0 or later. Older versions have a bug that prevent reading large NFC tag records, and there are differences in the expected YAML syntax.

If you are not already familiar with ESPHome, please review these resources before proceeding since I can't provide a full tutorial here:
- https://esphome.io/install/getting-started/
- https://esphome.io/guides/physical_device_connection/
- https://esphome.io/guides/yaml/#secrets-and-the-secrets-yaml-file

There are also lots of YouTube tutorials for getting started with ESPHome, just make sure to watch one released after June 2026 since ESPHome did a major interface refresh around that time.

After installing the device builder, make sure you've setup your Wifi network name and password (3 dots in the top right, "Set up Wi-Fi") before proceeding. 

### New Device
Create a new device, select Import From File, and select the `freems-library.yaml` file in this repo. Ignore any warnings it raises about missing sections and save it. It probably auto-saved if the Save button can't be clicked.

Create another new device, and this time select Create New Project. For the board selection, search for `d1 mini` and select `WEMOS D1 MINI ESP32` (not the `ESP8266` version). This device is going to be tied to one specific AMS unit (presumably connected to one specific printer), so give it a name that references your printer+AMS (if you have multiple of either).

It will create a YAML config for this device, with an auto-generated API encryption key, wifi details (make sure you've set those in your Secrets in the top-right three-dot menu), and several other defaults. You're going to copy in the contents of the `freems-device.yaml` file here into your config, but overwrite any of the blocks that have the `# use your block` comment with the block that was auto-generated for you. For example, the `api` block provided in this project:
```yaml
api: # use your block
  encryption:
    key: "bAsE64="
```

Should be replaced with the one that was generated for you, which will look more like this:
```yaml
api:
  encryption:
    key: **********************************************
```

Moving forward, a customized YAML file based on the `freems-device.yaml` file will be referred to as a Device File. The copied (unmodified) `freems-library.yaml` file will be called the Library File. The Library File contains all the shared core logic, and each Device File imports it.

### Customizing

Before proceeding, ensure you have your [QRSpool server](https://github.com/Aptimex/QRSpool#quick-start) setup and successfully communicating with your printer.

The `substitutions` block at the bottom of the Device File file is how you will customize each device for your setup.

Most of the values there have comments explaining their purpose. You should review them all, and at a minimum you should make sure the appropriate secret values that it uses (`qrspool_server_url`, `qrspool_user`, and `qrspool_pass` for your [QRSpool server](https://github.com/Aptimex/QRSpool#quick-start)) are set in your ESPHome Secrets store (see the 3-dot menu in the top-right).

![ESPHome Secrets](media/esphome-secrets.png)

The `reader_X_jumper` variables at the very bottom control which PN532 reader is mapped to which AMS slot (1-4). The custom PCB labels the physical headers J1-J4, and by default maps J1 to the first (leftmost) AMS slot, J2 to the second, etc. Depending on how you orient the ESP32 assembly inside the AMS, it may be helpful to change these mappings to keep the cable management clean. You can use those four variables to control which jumper (J1-J4) each reader (slot) is connected to. For example, if you want to connect the reader mounted next to the third AMS slot to the J1 header, set `reader_3_jumper: *J1`. 

**DO NOT MODIFY OR DELETE** the `jumper_jX` lines. These are the the unchangeable physical GPIO-to-PCB mappings. They have to be present to make the `reader_X_jumper` lines work properly.

### Installing

Your Device File is the one you should install onto your ESP32. You will need to [physically connect it](https://esphome.io/guides/physical_device_connection/) to your computer the first time you do this, but any subsequent updates can be installed wirelessly. 

If you have multiple AMS units that you want to use with the FreeMS, just follow the same process to create a new unique Device File with appropriate customizations; there's no need to make extra copies of the Library File. 

If updates are made to the `freems-library.yaml` file in the future, just replace the old contents with the new contents and then wirelessly re-install each of your Device Files.

### Done

At this point your hardware setup is complete! You should be able to verify it's reading tags correctly through HomeAssistant, your QRSpool server, and/or the logs from ESPHome, depending on your setup.

All the sections below provide supplemental information that you can skip if you want, but may be helpful to know for getting the most out of this project.

## Writing and Attaching Tags

If you have an Android phone, you can use the [QRSPool Tag Builder](https://qrspool.com/tag.html) site in Chrome to easily write filament data to your RFID tags for use with the FreeMS readers. See the [NFC Tags section of the QRSPool Readme](https://github.com/Aptimex/QRSpool#nfc-tags) for more info and alternative options for iPhone users. 

RFID tags should be placed approximately 60mm from the center of the spool (in accordance with the [OpenTag3D spec](https://opentag3d.info/spec.html#mechanical-standard)). If you have spools with diameters significantly less than the 200mm used by Bambu (and most other manufacturers these days), you may have to manually adjust this placement for the readers to get a reliable read. 

A 3D-printable 60mm-radius ring is included in the 3D printable mounts model (https://makerworld.com/en/models/3728790-freems-3rd-party-filament-rfid-for-ams-2-pro) to aid with placement. Make sure your NFC tag overlaps with the ring (the closer to the tag center, the better) for a reliable read on most spools.

![Ring aid](media/ring-aid.png)

## LED Feedback

- The ESP will flash the built-in blue LED once every time a reader successfully reads and parses a NFC tag. 
- Two quick blue flashes means a reader detected a tag, but was either unable to read it or failed to parse any relevant data from it.
- The blue LED will remain on while the HTTP POST to change filament settings is being sent to the QRSpool server and waiting for a response. This typically lasts 1-2s. This is a blocking action, no other tag reads can occur while this is happening.


## Wiring Diagram

Here's a simplified ASCII diagram for reference:
```
  +-----------------+
  |   ESP32         |
  |   D1 Mini       |
  |                 |
  |  GPIO18 +----- CLK (all 4 PN532s)
  |  GPIO19 +----- MISO (all 4)
  |  GPIO23 +----- MOSI (all 4)
  |                 |
  |  GPIO22 +----- CS #1 -------------+
  |  GPIO21 +----- CS #2 ----------+  |
  |  GPIO17 +----- CS #3 -------+  |  |
  |  GPIO16 +----- CS #4 ----+  |  |  |
  |                 |        |  |  |  |
  |                 |        R  R  R  R
  |                 |        |  |  |  |
  |  3V3  +--- VCC (all 4) --+--+--+--+
  |  GND  +--- GND (all 4)
  +-----------------+

R=10kΩ
```

Here's the full wiring diagram from the KiCad project for the PCB board (sorry it's so messy, this was my first ever KiCad design):

![KiCad Wiring Diagram](media/kicad-wiring.png)

The source files are also included in the PCB folder so you can open/view/modify it yourself in KiCad.

Note: SPI does not require pull-ups on data/clock lines. However, each CS pin should have a 10kΩ pull-up to 3.3V to ensure the PN532 is deselected at boot. Without these, floating CS pins can cause unexpected SPI traffic, leading to random and unpredictable issues (especially during boot).

## Tag Support

Two tag formats are currently supported for reading: QRSpool's custom OpenSpool-derived tags (`OS1.0`, which you must attach to your 3rd-party spools), and Bambu's first-party MiFare Classic 1k tags. Support for Bambu tags are included because the PN532 readers frequently interfere with the normal AMS readers (despite my attempts to minimize this), so this support provides a workaround for that known issue. Data from both types of tags gets normalized to the JSON data format expected by the [QRSpool server's /setFilament endpoint](https://github.com/Aptimex/QRSpool#post-setfilament). By default the QRSpool server will refuse to overwrite slots that were properly detected by the AMS, so reading Bambu tags here provides strictly a backup for times when the AMS fails.

I'm tentatively planning to add support for the full [OpenSpool](https://openspool.io/rfid.html) and [OpenTag3D](https://opentag3d.info/spec) formats sometime in the future, pending verification that they can be reliably read during the short available read windows.

ESPHome doesn't currently have the necessary low-level support required to read encrypted Bambu tags directly, so this repo provides a custom component to add that functionality. End-users don't need to worry about this (the provided YAML files handle that seamlessly), but for those curious the code is in the `components/` folder. Core logic for that is based on info in the [Bambu-Research-Group/RFID-Tag-Guide](https://github.com/Bambu-Research-Group/RFID-Tag-Guide/blob/main/deriveKeys.py) repo.

## Current Issues and Limitations

The QRSpool backend is primarily designed to apply filament profiles that you have saved in your slicer. Bambu printers internally store profile IDs for slots, not specific print settings like nozzle and bed temperatures. So you can't use this project to directly apply arbitrary temperature settings for a filament slot stored on a RFID tag. You must configure a profile for custom temperatures in Bambu Studio, which the RFID tag will then reference (or just reference the built-in Bambu brand profiles, they're usually close enough). See the QRSpool README for more details.

Printable models for mounting the readers are currently only available for the AMS 2 Pro. Modifying the mounts for the original AMS probably wouldn't be too hard, I just don't have one so I can't. The coil placement on the AMS Lite makes this much more difficult (both in physical placement and in avoiding interference), so I'm not sure if that will ever be supported. I originally tried to design this project for the Lite but couldn't overcome the interference issues.

This project involves putting several electronic components inside the AMS. I have no idea if they will safely handle drying temperatures (I don't use the drying feature), so I strongly recommend removing them before drying if you do use that feature.

This project ultimately sets filament in the same way that Bambu Studio/Handy/Connect does. Bambu have intentionally made it so only the AMS itself can apply the settings needed to enable automatic tracking of remaining filament on a spool, so there's no way to add that same functionality for 3rd-party spools.

Currently the added RFID readers sometimes interfere with the normal AMS read operations. To compensate I've added support for reading Bambu's tags to this project when the AMS fails, but if reliable remaining-filament-tracking for Bambu spools is important to you, you may want to pass on this project until if/when that gets resolved.

## Testing Notes

Recording some observations and design decisions here to prevent others from re-working some of the same issues I went through. 

- The AMS can get away with using one reader for two spools because it has logic to detect when two tags are present at the same time and rotates the second spool's tag out of the way when this happens. Since that rotation can't be directly controlled or detected, this project needs one dedicated reader per spool to get clean reads (which is also how the AMS Lite works).
- Even with the current ferrite+aluminum blocker, placing the RFID readers too close to the AMS reader coils causes major instability for both readers. The blocker's main purpose is to block tag reads from one side (and interference from metal near the outside the AMS), which it does effectively.
- Both the ferrite sheet and aluminum sheet are critical components of the blocker, you can't use just one or the other: aluminum alone renders the reader non-functional, and ferrite alone doesn't fully block reading tags on the other side. The ferrite also must sit between the reader and aluminum or you hit the same non-functional problem as lone aluminum.
- I encountered frequent but erratic issues with readers suddenly not working when using only one ferrite sheet. Adding a second sheet eliminated that issue entirely. Unclear if the second sheet itself is doing anything useful, or if it's just the extra spacing added between the reader and aluminum foil that solved the issue.
- The current sizes of the ferrite and aluminum squares are largely arbitrary. You for sure must have the ferrite extend beyond the edge of the RFID coil, but I have no idea if it would perform better with larger or smaller overlap, or with a different size aluminum backing. These are just the first sizes I used that happened to work consistently, so I stuck with them. 
- Getting NFC-specific ferrite sheets is important. Cheap generic ferrous sheets (non-magnetic, but magnets stick to them) do not work at all. Magnetic sheets also don't work.
- The cutout corner of the printed frames is because they were originally designed to mount to the AMS Lite, and that corner was hitting the spool holder. I'm keeping the cutout so the frames can be re-used without changes if I ever get that version working.

## Comparison to SpoolEase

Full disclosure: SpoolEase can achieve mostly the same thing as this project, and may cost a bit less in hardware components, depending on current prices and discounts on the Chinese marketplaces. I didn't realize that until after I had already gotten this project working, so there's a lot of overlap.

Aside from that potential cost difference and all the inventory tracking features, here are the main differences I'm aware of that you should consider:

FreeMS Pros:
- FreeMS is possible to use with local printers that are cloud connected (not in Developer mode), with some additional setup.
- FreeMS may more reliably detect which AMS slot you are changing than SpoolEase since each slot gets a dedicated NFC reader.
- FreeMS natively integrates with HomeAssistant. 
- If FreeMS has hardware problems, you can easily fall back on using QRSpool with your smartphone with the same tags.
- If you have an Android phone, setting up your NFC tags via the QRSPool website is much faster and easier
- FreeMS has slightly less friction for basic everyday use
- A planned future update will enable FreeMS to parse NFC tags that are formatted according to existing open standards. SpoolEase uses a proprietary format that integrates with its inventory management system.

FreeMS Cons:
- FreeMS does not currently integrate with the external spool, SpoolEase does.
- FreeMS requires a separate server to run the QRSpool backend and the ESPHome backend; SpoolEase is standalone.
- FreeMS has no display, just blinking LED feedback. Debugging requires accessing the ESPHome logs.
- Hardware setup for FreeMS is more involved (soldering, mounting, routing wires, power, etc).
- FreeMS hardware goes inside the AMS, and may need to be removed before using filament drying features (untested) on the AMS 2 Pro.
- FreeMS currently only has mounts for the AMS 2 Pro. I hope to eventually add mounts for the original AMS, but am not sure if the AMS Lite will ever be supported. Spoolease supports all AMS units.
- The QRSPool backend is primarily designed to support filament profiles that Bambu Studio (and the printers themselves) ship with. While its possible to setup custom ones that work with FreeMS, SpoolEase currently has better options for handling that with its custom slicer. I use Bambu brand filament settings for all my filaments.

## AI Disclaimer

I used Claude to help write a lot of the code for this project. After the core proof-of-concept was developed and confirmed working, all edits were individually scoped against the architecture that I planned out, and then further reviewed/edited by me before moving on to the next edit. I've personally tested all functionality as thoroughly as I could over several months, and made many further code adjustments during that time to ensure everything works smoothly and reliably in the real world. 

The vast majority of the user-facing documentation has been written by me alone (for better or worse).
