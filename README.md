# BIG SCREEN SFX

**Sound effects for people making movies, on the M-VAVE FM-1.** 224 sounds in 14 banks: footsteps, doors, fights,
sci-fi, weather, animals, birds, vehicles, explosions, horror, cartoon, tech, crowds and transitions. Play them on the
keys in time with your picture. The FM-1 is a USB sound card, so your video editor records exactly what you play.

![BIG SCREEN SFX on the FM-1's screen](docs/img/screen-playing.png)

- **Nothing is a recording.** Every sound is made as it plays, from oscillators, noise, crackle and resonators that
  ring like wood, metal, glass or a bell. So no two hits are ever the same: twenty footsteps sound like twenty
  footsteps, not one footstep twenty times. KNOB 4 sets how different each one is.
- **A picture of every sound.** The screen shows what you just played, big, with its name. HOME shows the whole bank:
  every key's picture and name. In [FM-1 Big Screen](https://aikellogg.com) it fills a TV.
- **Made for the edit.** Distance, pitch, length and variation on the knobs; 14 spaces from a small room to a canyon,
  a phone line, a walkie-talkie or underwater; slow-mo, a Doppler flyby, a trailer boom under any hit, muffled behind a
  wall, old film, pan; a slate to line the sound up with the picture; and a cue pass you record and play back.

## The controls

| Control | What it does |
|---|---|
| **Keys** | Each white key plays its own sound of the bank. Each black key plays a **bigger** version of the sound on the white key to its left (lower, longer, louder). Velocity: a soft tap is a quieter hit. |
| **PRESETS** | The bank (1 to 14). **OCT-** and **OCT+** step through the banks too. |
| **SELECT** | **In pitch**: one sound across all 27 keys, played like an instrument (a laser melody, tuned impacts, a cow choir). Turn it back to the start for **MAP**: a sound on each key. |
| **ALGORITHM** | The space: DRY, ROOM, HALL, CAVE, CHURCH, OUTDOORS (a slapback), CANYON (long echoes), STADIUM, TUNNEL (a metal pipe), PHONE, RADIO, WALKIE-TALKIE, MEGAPHONE, UNDERWATER. |
| **KNOB 1** | Distance: close and dry to far away, darker and quieter with more of the room. |
| **KNOB 2** | Pitch: down makes everything bigger, up makes it smaller (plus or minus an octave). |
| **KNOB 3** | Length: from a quarter as long to four times as long. |
| **KNOB 4** | Variation: how different each hit is from the last (pitch, level, length, timing). |
| **FX** | SLOW-MO: an octave down, twice as long, more room. |
| **LFO** | FLYBY: each sound passes by, left to right, up in pitch coming and down going (Doppler). |
| **ENV** | BOOM: a trailer's low hit under every sound. |
| **EDIT** | MUFFLE: from behind a wall or a closed door. |
| **GLO** | OLD FILM: mono, thin, with the crackle of an old print. |
| **SEL** | PAN: center, left, right, random (each hit somewhere else), or a sweep. |
| **ARP** | LATCH: held sounds (rain, an engine, a crowd) keep going after you let go; press the key again to stop it. |
| **SEQ** | A tap: the SEQUENCER (below). Held a second: the SLATE, a beep, then a clap: one sharp peak to line the sound up with the picture. |
| **REC** | Record a cue pass: every key you play, in time. Press again to stop. |
| **PLAY** | Play the cue pass back (from its first sound). Press again to stop. |
| **HOME** | The key map (every sound of the bank with its picture), then the controls, then back. |
| **SAVE** | Keeps your settings and the cue pass for the next time. |
| **MASTER** | The volume. |

## The sequencer

![The sequencer](docs/img/sequencer.png)

A tap on **SEQ** turns the keys into a step sequencer: 8 tracks of 16 steps, a sound effect on each track, each
track's picture at the left of its row and the playhead moving across. It starts with a foley beat (a kick for the
bass drum, a slap for the snare, gravel for the hi-hat, a pop, a dog, a laser).

| Control | In the sequencer |
|---|---|
| **White keys** | The 16 steps of the track: on or off. They light where the steps are, and the playhead runs across them. |
| **Black keys**, **OCT- / OCT+** | The track (1 to 8): it plays its sound. |
| **PRESETS** | The track's bank. **SELECT**: its sound (on into the next bank), each one played as you turn. |
| **KNOB 1 / 2 / 3** | Tempo, swing, the track's volume. **KNOB 4**: variation, so the loop never sounds the same twice. |
| **PLAY** | Start or stop the loop. **REC**: clear the track. **SAVE**: keep the pattern. |
| **SEQ** | Back to the keys, the loop still playing: play over it. The spaces, slow-mo, flyby, boom and old film work on the loop too. |

A held sound (rain, an engine, a crowd) holds until the track's next step, so one step at the start keeps it going.
The steps are timed inside the sound engine, to a third of a millisecond.

MIDI: notes in play the keys (folded onto the FM-1's 27), a program change picks the bank (0 to 13). The keys send no
MIDI out, so a computer app listening to the FM-1 (FM-1 Big Screen's own sounds) never plays over the effects.

## The sounds

| Bank | The 16 sounds, low key to high (★ keeps going while you hold the key, or with LATCH) |
|---|---|
| 1. **Footsteps** | Concrete, Wood Floor, Gravel, Grass, Snow, Metal Grate, Puddle, Sand, Leaves, High Heels, Boots, Sneaker Squeak, Stairs, Walking ★, Running ★, Tiptoe |
| 2. **House & Doors** | Knock Knock, Door Creak, Door Slam, Latch, Doorbell, Old Phone ★, Clock Tick ★, Drawer, Light Switch, Keys, Glass Clink, Pour Water ★, Typing ★, Camera, Zipper, Paper ★ |
| 3. **Fight & Impact** | Punch, Kick, Slap, Body Fall, Whoosh, Sword Swish, Sword Clash, Bone Crack, Arrow, Thud, Metal Hit, Wood Hit, Glass Break, Crash, Boxing Bell, Big Impact |
| 4. **Sci-Fi** | Laser, Blaster, Phaser ★, Charge Up, Power Down, Force Field ★, Teleport, Warp, Robot, Servo, Computer ★, Alarm ★, Sonar, Alien, Spaceship ★, Sci-Fi Door |
| 5. **Weather & Nature** | Rain ★, Heavy Rain ★, Thunder Clap, Distant Thunder, Storm ★, Wind ★, Howling Wind ★, Ocean Waves ★, Stream ★, Waterfall ★, Fire ★, Campfire ★, Crickets ★, Dripping ★, Lava ★, Ice Crack |
| 6. **Animals** | Dog Bark, Dog Growl, Cat Meow, Cat Hiss, Cow Moo, Horse Whinny, Horse Gallop ★, Pig Oink, Sheep Baa, Goat, Lion Roar, Elephant, Monkey, Frog Croak, Snake Rattle ★, Wolf Howl |
| 7. **Birds** | Songbird, Sparrow, Robin, Crow Caw, Owl Hoot, Rooster, Chicken, Duck Quack, Goose Honk, Seagull, Eagle Cry, Dove Coo, Woodpecker, Parrot, Hummingbird ★, Dawn Chorus ★ |
| 8. **Vehicles** | Engine Idle ★, Engine Rev, Car Horn ★, Truck Horn ★, Tire Screech, Car Pass By, Police Siren ★, Ambulance ★, Helicopter ★, Jet Flyby, Prop Plane ★, Train Horn ★, Train ★, Bike Bell, Motorcycle, Car Door |
| 9. **Explosions** | Explosion, Big Explosion, Distant Blast, Gunshot, Ricochet, Machine Gun ★, Cannon, Firework Launch, Firework Pop, Debris, Rumble ★, Glass Shatter, Collapse, Fuse ★, Dynamite, Shockwave |
| 10. **Horror & Tension** | Braaam, Riser, Downer, Heartbeat ★, Drone ★, Sting, Ghost Whisper ★, Creaky Floor, Screech Strings, Reverse Swell, Deep Hit, Chains, Wind Chimes, Metal Scrape, Slow Clock ★, Jump Scare |
| 11. **Cartoon** | Boing, Slide Up, Slide Down, Pop, Bonk, Honk, Zip Away, Splat, Wobble, Bubbles ★, Squeak, Twinkle, Spring, Drum Roll ★, Rimshot, Sad Trombone |
| 12. **Ui & Tech** | Beep, Error, Confirm, Notification, Countdown, Camera Beep, Morse Sos, Dial Tone ★, Busy Tone ★, Modem, Static ★, Radio Tune, Geiger ★, Heart Monitor ★, Flatline ★, Old Computer ★ |
| 13. **Crowd & Ambience** | Applause ★, Cheer, Crowd Murmur ★, Room Tone ★, City Traffic ★, Office Hum ★, Forest ★, Night ★, Cafe ★, Church Bell, Clock Tower, School Bell ★, Stadium Horn ★, Crowd Gasp, Crowd Ooh, Boo |
| 14. **Transitions** | Whoosh Short, Whoosh Long, Swoosh Up, Riser, Downer, Boom Hit, Reverse Cymbal, Tape Stop, Vinyl Scratch, Glitch, Camera Flash, Projector ★, Tv Switch, Sparkle, Magic Chime, Trailer Hit, Boom, Slate |

## Installing

Back up what your FM-1 has first, then with M-Flasher:

    M-Flasher download-mode                       # (SLOOP and some others: hold OCT- and OCT+ for 5 seconds instead)
    M-Flasher backup ~/Documents/M-Flasher/backups
    M-Flasher firmware app/build/big-screen-sfx.fwsc --yes --restart

The FM-1 shows up as **SFX FM-1** (USB MIDI and USB audio): record it in your video editor as a sound card. If FM-1
Big Screen is open on the computer, set its Sound to **FM-1 only** so it doesn't play a sound of its own. To go back,
restore your backup with M-Flasher.

## How it works

Each sound is a recipe of up to three layers (`app/recipes.c`): a source (sine, triangle, saw, square, white or
brown noise, a crackle of clicks, FM, or four resonators tuned like wood, metal, glass, a bell, a plate, a drum skin or
a tine) through a state-variable filter, under an envelope that can repeat in bursts (knocks, footsteps, a gallop),
with pitch and filter sweeps and an LFO (`app/sfx.c`). After the voices come the space (a phone's band, a radio's
drive, a canyon's echo, a pipe's comb), an 8-line feedback delay network for the room, and a smooth limiter. Every
sound has its own gain (`app/trims.c`, measured by `tools/trims.py` in the simulator) so all 224 come out about as
loud as each other.

It runs on the FM-1's own chip: 12 voices (a 13th takes the place of the quietest), the audio path in RAM. Measured
in Joakim Eriksson's [FM-1 emulator](https://joakimeriksson.github.io/fm1-emu) at the chip's real cycle counts:
eight held weather beds (24 layers) use 71% of the processor, eight fight sounds 38%, and sixteen keys held at once
never break up (`tools/cpu.py`).

## Building

With fm1-base's toolchain (`base/tools/get_toolchain.sh`):

    python3 base/tools/build.py app            # the FM-1: app/build/big-screen-sfx.fwsc
    python3 base/tools/build.py app --host     # the simulator: app/build/host/big-screen-sfx_host
    app/build/host/big-screen-sfx_host app/tests/tour.txt OUT   # screenshots and a WAV of every bank

`tools/build_icons.py` makes the pictures (`app/icons.c`), `tools/trims.py` the gains.

## Credits

- Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal (MPL-2.0), from its template.
- The pictures are [Noto Color Emoji](https://github.com/googlefonts/noto-emoji) by Google (SIL Open Font License 1.1).
- Made by Patrick Kellogg ([aikellogg.com](https://aikellogg.com)). MIT licence (LICENSE).
