
I'm gonna do what I like to call mini unified internet message subsystem.  (Unirc) 

You write a message in .md style text, but with nice features like "also add these images" and just send it, using a system. It can be text, irc,discord, irc, email,or even over that lora radio. 
Message type: .md type by default. Widely understood. 
Alternate types: can send html,xml. 
Headers are trivially included, as we start the message with ||>>>filename.fileformat(auto assigned)<<<|| body.md ||<<<end>>|| 
If it's an attachment or text we just abstract that away. You pick it by your format anyway, and the system itself applies the formatting. 

You see: 

Messanger
..
Select message type [text,raw,,email,irc, sirrcs (seras internet relay rich chat system) 
Once you select an option(determines what you can add) it moves to the next screen: 
Body: your text 
Attatchments 
Communication protocol 
Send, send later, send on event occur

Attatchments: 
Text 

Quick response mode means it automatically sets the config to respond to a message when texting another person back. If you receive a text over Wi-Fi style IRC, it will respond based on the identified type. You can of course manually switch this. 

When sending a message, it'll be shown the estimated time over that protocol. 

What I mean is some payloads can only be sent over some pipes without override

But yeah I was gonna use a comparability lut, then a second lut for "overrides" (like you can send an image over lora.... But it'll take forever)
## Three layers

1. Hardware awareness (`yapSys_enums.h`). Comm types, speeds, latency, and the compat matrix (protocol × OFV mode).
2. Payload is a view of the filesystem type table. Extensions and tags live in `d_sdc.h`. Size, split, and frame live in `ofv_lut`. `yap_payload.h` only maps the frame enum.
3. Services (`messanger_services.h`). Built-in list plus a dynamic register for internet messengers. Each service declares the transports it can use.

## Sort by payload

`yap_sort_routes(mode, size, out, max)` walks the service list, keeps the ones whose transports can carry that mode, applies the size budget, estimates seconds from `TransmitterSpeeds`, and ranks fastest first. Override is flagged. Split is flagged when the payload is larger than the chunk.

Send and receive live in `yap_backend`. An app picks the output and calls `yap_send`. LoRa and an HTTP POST are the links that move bytes. CC1101 is refused. `yap_poll` delivers a LoRa frame to `yap_on_recv`. The compose screen stays a stub. The sorter still only ranks.
