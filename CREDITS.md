# Credits

BEACON Buddies was written by Jay Chugstein for the POOM handheld. Its own code is under the MIT
licence (see `LICENSE`). The 111 buddies, their names and their sprites were drawn for this game, and the sounds were written for it.

## Code BEACON Buddies builds on

BEACON Buddies is an app for the POOM firmware and is built inside it. It calls these parts of
the firmware; none of their code is copied into BEACON Buddies' files.

| Part | By | Licence | What BEACON Buddies uses it for |
| --- | --- | --- | --- |
| [POOM firmware](https://github.com/The-POOM/the_poom): board, button driver, buzzer and WS2812 LED drivers | THE POOM | MIT | buttons, sounds, the lights |
| POOM modules `poom_ble_scan`, `poom_wifi_observer`, `poom_scanner_core`, `poom_imu_stream`, `poom_led_rainbow`, `poom_sbus`, `poom_arduboy_display` | THE POOM | part of the POOM firmware | listening for Bluetooth, Wi-Fi and Zigbee, holding still, the screen |
| [ESP-IDF](https://github.com/espressif/esp-idf) (with FreeRTOS and NVS) | Espressif Systems | Apache-2.0 (FreeRTOS: MIT) | the framework the firmware runs on, and saving progress |

The large letters (`sm_font_big` in `sigmon_font.h`) are the classic 5x7 font shapes from the
[Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library) library, as found in the
Arduboy and the POOM firmware. They're used under Adafruit's BSD licence, printed in full at the
end of this file. The title's letters are based on [Poppins](https://github.com/itfoundry/Poppins) Bold by Indian Type Foundry
(SIL Open Font License 1.1), refitted to the screen's dots. The small font was drawn for this game with wide M, N and W so they read
clearly.

## Lists BEACON Buddies uses to name gadgets

| List | From | What it's for |
| --- | --- | --- |
| Wi-Fi and Bluetooth maker codes (OUIs) | the IEEE Registration Authority's public registry, looked up through [maclookup.app](https://maclookup.app) and the [netaddr](https://github.com/netaddr/netaddr) library | naming gadgets by the first half of their address |
| Bluetooth company IDs, service numbers and appearance values (the list of gadget kinds) | the Bluetooth SIG's [Assigned Numbers](https://www.bluetooth.com/specifications/assigned-numbers/) | naming Bluetooth gadgets by what they send |
| Device types in Windows' Bluetooth beacon | Microsoft's published [MS-CDP](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-cdp/) protocol document | telling Windows laptops, tablets and phones apart |
| Default network and Bluetooth names (like a robot vacuum's setup Wi-Fi) | each maker's own manuals and help pages | naming a gadget by the name it comes with |

Only the numbers are used; no text from these lists is copied.

## Ideas BEACON Buddies borrows

No code was copied. The idea of walking around and catching creatures comes from
location-based monster games, and the idea of mapping signals as you walk comes from
wardriving. BEACON Buddies isn't connected with or endorsed by any game company, or by THE POOM.

## Help

BEACON Buddies was designed by Jay Chugstein, with coding help from Claude, an AI assistant
made by Anthropic.

## Adafruit GFX licence (for the large letters)

```
Software License Agreement (BSD License)

Copyright (c) 2012 Adafruit Industries. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

- Redistributions of source code must retain the above copyright notice,
this list of conditions and the following disclaimer.

- Redistributions in binary form must reproduce the above copyright notice,
this list of conditions and the following disclaimer in the documentation
and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE
LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
POSSIBILITY OF SUCH DAMAGE.
```
