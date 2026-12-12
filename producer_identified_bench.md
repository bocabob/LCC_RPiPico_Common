# Producer Identified fix: bench check for PixelLights and Clock_Lights

**Written 2026-12-12. Both nodes passed it the same day: see [Results](#results).** About 10 minutes per node. Do the same steps on each.

**What changed.** `Callbacks_on_consumed_event_identified()` acted on every Producer Identified message as if the
event had been sent, whether it said Unknown, Valid or Invalid. So the lights could change whenever another node
answered an Identify or announced its events at boot, and the toggle events flipped. Now a Producer Identified
changes the lights only when it says **Valid**, and never for All Toggle, Effects Toggle or Dimmer Toggle. The real
event (Event Produced) works as before.

The software version is still 33.1. `built=` in the console's boot lines tells the new build from the old.

## Set up

- The node on the bus with JMRI, a string on connector 1, and the serial console open (115200). The console shows
  ` String =0` each time the node acts on an event for String 1.
- In JMRI, open the node's configuration and copy String 1's event IDs: **All On**, **All Off**, **All Toggle**,
  **Effects Toggle**, **Dimmer Toggle**. Close it without writing.
- In JMRI, open **LCC** (or **OpenLCB**) **> Send Frame**. Use the part headed "Send OpenLCB event message with
  eventID": the event ID field, the Unknown / Valid / Invalid selector, and the buttons. Leave the source alias as it is.
- Type `p` in the console to log messages, so you can see each one arrive (`Rx: :X19547...` is Unknown,
  `19544` Valid, `19545` Invalid).

## 1. See the fault on the old firmware (before loading the new)

1. [ ] String 1 on. Event ID = **All Toggle**, selector **Unknown**, click **Send Producer Identified** twice.
   **Expected:** the string goes off, then on, with ` String =0` each time. That is the fault. If nothing happens,
   stop and tell Claude: the fix would be for something that doesn't occur.

## 2. The new firmware: Producer Identified

Load the new build (IDE upload, Flash Size "4MB (Sketch: 2MB, FS: 2MB)"), then type `p` again.

2. [ ] **All Toggle:** **Send Producer Identified** with Unknown, then Invalid, then Valid. **Expected:** three `Rx:`
   lines, no ` String =`, and the string stays on.
3. [ ] **Effects Toggle** and **Dimmer Toggle:** the same three each. **Expected:** the same, nothing changes.
4. [ ] **All Off:** Unknown, then Invalid. **Expected:** the string stays on. Then Valid. **Expected:** it goes off.
5. [ ] **All On:** Unknown, then Invalid. **Expected:** the string stays off. Then Valid. **Expected:** it comes on.
   The console shows only ` String =0` and a `0` here, with no `A On ...`: All On never prints that line.

## 3. The real events still work

6. [ ] **All Toggle**, click **Send Event Produced** twice. **Expected:** off, then on.
7. [ ] **Dimmer Toggle**, twice: dim, then bright. **All Off** then **All On**, once each: off, then on.

## 4. A real Identify, answered by another node

8. [ ] Click **Send Global Identify Events**. **Expected:** many `Rx:` lines and no change to any string. On its own
   this proves little: the old firmware passes it too, unless some node on the bus produces one of the lights'
   events. Step 9 sets that up.
9. [ ] With Roundhouse on the bus, copy its Door 1 **Door Open** event ID into the lights node's String 1
   **All Toggle**, write it, and restart the lights node (events are registered at boot). Then:
   - **Send Global Identify Events**. **Expected:** Roundhouse answers for that event, and the string does not change.
   - Restart Roundhouse. **Expected:** it announces its events as it logs in, and the string does not change. (If the
     boot also moves door 1 open, the string does toggle: that is the real event.)
   - Put String 1's own All Toggle ID back and restart the lights node.

Skip step 9 if Roundhouse isn't handy: steps 2-5 send the same messages.

## Results

| | PixelLights | Clock_Lights |
|---|---|---|
| 1 (the fault, old firmware) | seen 2026-12-12 | not reported |
| 2-5 (Producer Identified) | passed 2026-12-12 | passed 2026-12-12 |
| 6-7 (real events) | passed 2026-12-12 | passed 2026-12-12 |
| 8-9 (a real Identify) | passed 2026-12-12 | 8 passed 2026-12-12; 9 (optional) not reported |

**PixelLights (`05.01.01.01.94.0F`), step 1, 2026-12-12 (the user), old firmware: the fault is real.** Producer Identified
Unknown for String 1's All Toggle (`...94.0F.00.10`), sent twice, turned the string off and then on:

```
Rx: :X19547E6FN05010101940F0010;
 String =0
A Off ...
Rx: :X19547E6FN05010101940F0010;
 String =0
0A On ...
```

**PixelLights, steps 2-5, 2026-12-12 (the user), new firmware: passed.** The lights did as expected in every
case (the user), and the console agrees. The order was Unknown, Valid,
Invalid for the toggles, and Unknown, Invalid, Valid for All Off and All On:

| String 1's event | Unknown `19547` | Invalid `19545` | Valid `19544` |
|---|---|---|---|
| All Toggle `...00.10` | nothing | nothing | nothing |
| Effects Toggle `...00.13` | nothing | nothing | nothing |
| Dimmer Toggle `...00.14` | nothing | nothing | nothing |
| All Off `...00.0F` | nothing | nothing | ` String =0`, `A Off ...` |
| All On `...00.0E` | nothing | nothing | ` String =0`, `0` |

**PixelLights, steps 6-9, 2026-12-12 (the user), new firmware: passed as expected.** PixelLights is done.

**Clock_Lights, steps 2-8, 2026-12-12 (the user), new firmware: passed.** Steps 1 and 9, both optional here, were not
reported: the code is the same as PixelLights', which passed them.
