# Moza pot test

Turn a 360° hall-effect knob on an Arduino Nano, and the Moza R5 wheel turns to match. A normal pot sets how many knob turns go from full left to full right (1-10).

## How it works

- **Arduino** (`arduino/moza_pot/moza_pot.ino`) reads the hall knob on A1 as fast as it can (~9 kHz) and counts turns across the wrap point, so its position keeps going past 360° in both directions (16384 per turn). It also reads the range pot on A0 (16 reads summed, so `0..16368`). It sends `<position> <range> <raw>` as a text line about every 5 ms (115200 baud). The sketch and the app must match: the old one-number sketch won't move the wheel at all.
- **PC app** (`pc/MozaPot`) creates a DirectInput **spring** force-feedback effect on the wheel and moves the spring's centre point to wherever the pot says. The wheel base's own firmware then pulls the wheel to that angle. No Moza SDK needed: it is the same standard FFB that games use. The FFB updates run on their own thread at about 250 Hz.

The wheel always uses its full range: the spring offset covers ±half of the rotation angle set in Pit House. Only the knob's movement counts, not where it points:

- One knob turn moves the wheel `1 / range` of the way from full left to full right. With 900° in Pit House and the range pot at 3 turns, one knob turn is 300° of wheel.
- Changing the range never makes the wheel jump. It only changes how far the next knob turn goes.
- Turning past full lock does nothing: the wheel stays at the end, and turning back moves it again right away (after about 3° of knob). The knob never needs unwinding.
- **Hand mode**: when the knob has been still for **Let go after ms** (and the wheel has caught up), the app turns its spring and damper off, so you can turn the wheel by hand. The next knob movement (about 1.4° of knob) takes over from wherever the wheel is then, so it doesn't jump back. Set the box to 0 to never let go.
- The app starts in hand mode, so **Start** doesn't move the wheel; the first knob turn takes over from where the wheel is. **Centre** drives the wheel to the middle.

## Wiring

- Hall knob: supply to **5V** and **GND** (check its datasheet), signal to **A1**.
- Range pot: outer legs to **5V** and **GND**, wiper to **A0**.

The sketch assumes the hall output goes rail to rail (raw `0..1023` over one turn). Many sensors only swing about 0.5-4.5 V instead. Turn the knob slowly across the wrap point while watching **Raw** in the app, and put the lowest and highest values you see in `HALL_MIN`/`HALL_MAX` at the top of the sketch. If they are wrong, the wheel moves a bit too far or too little per turn, and stalls or jumps a little at the wrap point.

## Run

1. Upload the sketch (Arduino IDE, board "Arduino Nano"; try "ATmega328P (Old Bootloader)" if the upload fails).
2. Close the Arduino Serial Monitor, since only one program can have the COM port open.
3. `dotnet run --project pc/MozaPot`
4. Pick the COM port, then press **Start**. **Keep your hands off the wheel**: it moves by itself.
   Tick **Reverse knob** if the wheel turns the wrong way.
   For hand mode, turn off Pit House's own always-on centring spring if it has one, or the wheel springs back to the centre when the app lets go.
5. Tune:
   - **Spring**: how hard the wheel is pulled to the target. Raise it if the wheel is sluggish or stops short.
   - **Damping**: a damper effect (force against wheel speed) that adds to Pit House's damping. Raise it if the wheel overshoots.
   - **Max speed %/s**: how fast the target may move (100 = centre to full lock in 1 s, 0 = no limit). A fast pot flick becomes a ramp the wheel can follow instead of a jump it overshoots.
   - **Max accel %/s²**: how fast the target's speed may change (600 = 0 to 150 %/s in 0.25 s, 0 = no limit). The target eases into and out of its movement instead of starting and stopping at full speed. Lower it if the wheel surges ahead when you turn the knob quickly; raise it if the wheel feels slow to start.
   - **Smoothing ms**: rounds off the target so it glides instead of moving in small steps. Raise it if the wheel vibrates while moving slowly. Too high makes the wheel lag behind the pot.
   - **Let go after ms**: how long the knob must be still before the wheel is free to turn by hand (0 = never).
   - **Deadband**: no spring force when the wheel is this close to the target (same -10000..10000 scale). Try 20-50 if the wheel buzzes around the target.

## If the wheel vibrates

- Set **Damping** to 0 and see if the vibration goes away. At low speeds the base's speed estimate is noisy, so a strong damper (here or in Pit House) can buzz. Use the lowest damping that still stops the overshoot.
- If it buzzes even when the pot is still, raise **Deadband** a little, or lower **Spring**.
- If it only vibrates while moving slowly, raise **Smoothing ms**.

## If the wheel jumps when the knob takes over from your hand

Taking over relies on the wheel's X axis and the spring using the same scale (both cover the Pit House rotation angle). In knob mode, with the wheel standing still, **Wheel X** and **Spring** in the window should be almost the same. If they aren't, the scales differ, and taking over will be off by the same proportion.

## If the wheel jumps at one knob angle

That angle is the hall sensor's wrap point. Check `HALL_MIN`/`HALL_MAX` first (see Wiring). If the wheel jumps a whole knob turn's worth, the sensor's output swings slowly from top to bottom, and the sketch reads the in-between values as movement. Lower `MAX_JUMP` in the sketch.

## If the wheel surges when the knob starts quickly

Without an acceleration limit, a quick, long knob turn makes the target go from still to **Max speed** at once. The spring has to stretch before the heavy rim gets going, so the wheel falls behind, then shoots ahead to catch up, and only then settles at the target's speed. Lower **Max accel**, or raise **Damping** a little: both soften the surge.

## If the wheel doesn't move

- Check that Pit House's game FFB strength isn't 0 or very low. Spring/condition effects go through the same game-FFB path.
- Close any game or tool that might hold the wheel's FFB exclusively.
- The app takes the first FFB device with "MOZA" in its name (shown as `Device:` in the window). The steering axis is assumed to be X.
