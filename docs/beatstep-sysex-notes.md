# BeatStep SysEx notes

Notes on configuring the BeatStep's pads and encoders by SysEx. They were in
`behaviour_beatstep.h`, kept for a possible "second sequencer" mode that would
set the pads up from Nexus6. Nothing uses them yet.

The patched firmware still accepts all of these: it only changes how SysEx is
received, not what it does.

Source: <https://www.untergeek.de/2014/11/taming-arturias-beatstep-sysex-codes-for-programming-via-ipad/>

```
For future configuration of Beatstep pads, to implement a 'second sequencer' mode:-

from https://www.untergeek.de/2014/11/taming-arturias-beatstep-sysex-codes-for-programming-via-ipad/

PADS
----
The pads 1-16 have controller numbers 0x70 to 0x7F.
    F0 00 20 6B 7F 42 02 00 01 cc vv F7
        cc is the controller you like to program, 
        vv sets the mode: 0=off, 1=Silent CC Switch, 7=MMC, 8=CC Switch, 9=Note, 0x0B=Program Change. Hm. Makes you wonder which modes the missing values might activate.
            SILENT CC SWITCH MODE (VV=1) Works just like CC, but doesn’t light up the (red) pad LED while it is pressed, unlike the CC (vv=8) mode.

    Setting the parameters: Send F0 00 20 6B 7F 42 02 00 and then…
        …02 cc vv F7 to set MIDI channel (vv: channel-1, 0-15)
        …03 cc vv F7 to set the CC (vv from 0-127)

    The MIDI channel for all other parameters may be set to follow the global channel by using vv=0x41.

ENCODERS
----
The encoders 1-16 have controller numbers 0x20 to 0x2F, the large volume dial has controller number 0x30.
    F0 00 20 6B 7F 42 02 00 01 cc vv F7
        cc is the controller you like to program, 
        vv sets the mode: 0=off, 1=Midi CC, 4=RPN/NRPN.

    Setting the parameters: Send F0 00 20 6B 7F 42 02 00 and then…
        …02 cc vv F7 to set MIDI channel (vv: channel-1, 0-15)
        …03 cc vv F7 to set the CC number that is used.
        …06 cc vv F7 to set the behaviour: 0=Absolute, 1-3=Relative mode 1-3.
            Relative modes 1-3 send a delta. The center values are 64, 0 and 16, respectively.
            I.e. for RELATIVE1, turning a knob (slowly) clockwise yields 65, turning it anticlockwise yields 63. For RELATIVE2 it would be 1 and 127 respectively.

Global MIDI channel – F0 00 20 6B 7F 42 02 00 50 0B nn F7 (MIDI channel-1, 0-15)

STORE COMMAND:
    F0 00 20 6B 7F 42 06 mm F7
RECALL COMMAND:
    F0 00 20 6B 7F 42 05 mm F7
```
