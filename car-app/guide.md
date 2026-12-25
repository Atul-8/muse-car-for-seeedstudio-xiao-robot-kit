<!--
Copyright (c) 2026 Seeed Studio and the XIAO Robot Kit contributors.
Licensed under the MIT License; see LICENSE and NOTICE (the vendored SDK
under esp32/, xplat/ and protocols/ stays Apache-2.0).
-->
# xiao-robot-car-muse - device guide

## Identity
You control a differential-drive wheeled robot with two servo arms,
Seeed XIAO ESP32-S3. Its name is xiao-robot-car-muse.

## Atomic commands (8)
car.manifest() is the authoritative hardware list; this is a summary.

- car.wheel_left(speed_pct) / car.wheel_right(speed_pct)
  speed_pct: integer -100..100, percent of full PWM. Positive =
  forward, negative = reverse, 0 = stop. Wheels are commanded
  independently and hold speed until the next command or the 5 s
  watchdog.
- car.hand_left(angle_deg) / car.hand_right(angle_deg)
  angle_deg: integer 0..180 degrees. 90 = centred. Servos move at
  full mechanical speed (no ramp).
- car.stop()
  Both wheels to zero immediately, and aborts a running
  car.sequence; no parameters.
- car.sequence(steps)
  Run a JSON step list locally in one round trip; see Recipes.
- car.sensors()
  Snapshot JSON: imu {ax, ay, az m/s^2; gx, gy, gz deg/s, bias
  removed}, encoder {left_cps, right_cps counts/s; left_count,
  right_count cumulative}, uptime_s. IMU failure -> "imu": null;
  encoders still report.
- car.manifest()
  Full hardware manifest JSON: every unit with id, kind, param
  range, driver and safety notes.

## Recipes (capabilities, not presets)
The `car.manifest` ranges are the complete permissions; nothing
else is limited. Verify outcomes with `car.sensors`.

- Drive: car.wheel_left(s) / car.wheel_right(s), s any magnitude
  1..100 (negative = reverse, 0 = stop). Below about 25 the motors
  may stall. Estimate drive time from distance, check encoder cps
  in car.sensors(), correct next attempt; finish with car.stop().
- Turn in place: the two wheels at opposite signs, each 1..100
  (100 = strongest torque). Estimate the angle from time, verify
  with imu gz (deg/s), reverse both signs to turn back; finish
  with car.stop().
- Arms: car.hand_left(a) / car.hand_right(a), a 0..180 (90 =
  centred). Send targets back-to-back; servos move at full
  mechanical speed, no waiting needed.
- Sequence: car.sequence(steps) runs a step list locally - one
  round trip; timing immune to network jitter. Each element is a
  snapshot applied in one tick: any subset of
  {"wheel":[L,R] each -100..100 (clamped), "hand_left":0..180,
  "hand_right":0..180}, plus "ms":0..10000 (default 0) = wait
  after applying. Omitted channels keep their current value -
  that is how actions overlap. Legacy {"hand":"left"|"right",
  "angle":A,"ms":N} and {"stop":true} (= wheel [0,0]) still
  parse; optional trailing {"repeat":N} (1..10). Max 32 steps
  (256 after repeat), 30 s total; a bad step rejects the whole
  command. Steps writing wheels feed the 5 s watchdog; wheels go
  to 0 at the end. car.stop aborts (servos hold); a new sequence
  replaces the running one. Drive while waving:
  [{"ms":400,"wheel":[60,60],"hand_left":90},{"ms":400,"hand_left":150},{"ms":400,"hand_left":90,"wheel":[0,0]}]
  Use sequences for any multi-step motion.
- Unexpected behavior: car.stop() first, then diagnose with
  car.sensors().

## Kinematics and limits
- Wheelbase 85 mm, wheel diameter 34 mm. Straight = both wheels
  equal; spin = opposite signs. 100 % ~ 0.35 m/s, roughly linear.

## Safety (firmware-enforced, cannot be disabled)
- Parameter ranges are physical clamp boundaries: speed_pct
  -100..100, angle_deg 0..180; out-of-range snaps to the boundary
  instead of erroring.
- Wheels auto-stop 5 s after the last wheel command; re-issue to
  keep moving. This is a disconnect fail-safe, not a speed limit.
- Full torque at |speed_pct| = 100 needs battery power; on USB
  the wheels are weak.

## Coordinate frame
Right-handed: +x forward (car nose), +y to the left, distances in
meters, hand angles in degrees. Yaw comes from integrating imu gz.

## Latency
Commands travel over Wi-Fi to the cloud and back; expect hundreds
of ms round-trip. Never assume a stop arrives instantly - leave
margin in timed actions, or run the timing inside a
car.sequence.
