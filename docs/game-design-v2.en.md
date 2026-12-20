# Snap & Defuse — Dual ESP-Mosaico Co-op Game Design Document (v2.0)

> [!IMPORTANT]
> **Core Concept (`Keep Talking` × `Operation: Tango` × Mosaico Magnetic Docking)**
> Two ESP-Mosaico boards run the **exact same firmware image** with zero external expansion modules required. The second board is no longer just a static offline rulebook—it acts as a dual-mode tactical device combining a **📘 Static Defusal Manual** (*inspired by Keep Talking and Nobody Explodes*) and a **💻 Live Hacker Deck** (*inspired by Operation: Tango*). Players must shout intel across the table to decode classic modules, team up over millisecond-latency ESP-NOW for **split-axis hazard navigation, remote laser-gate overrides, and synchronized "3-2-1" dual-button locks**, and finally **physically snap the two boards together along the correct magnetic edge** to discharge the core.

---

## 1. End-to-End Lifecycle & State Flow

```mermaid
stateDiagram-v2
    [*] --> BOOT_ZERO: Power on both boards
    BOOT_ZERO --> SNAP_LOBBY: Baseline zeroed + first magnetic handshake (PAIRED)
    BOOT_ZERO --> SNAP_LOBBY: Ferromagnetic desk fallback (hold pair button 1.5s on both)
    SNAP_LOBBY --> SETTINGS: Tap Lobby Settings (Expert Timer toggle / Volume / Haptics)
    SETTINGS --> SNAP_LOBBY: Save to NVS & sync across peers
    SNAP_LOBBY --> ARMED_READY: Select mission + both players tap READY
    ARMED_READY --> SNAP_LOBBY: Cancel ready / swap roles / change mission
    ARMED_READY --> PLAYING_MODULES: Physically pull boards apart (RELEASE stable for 600ms)
    PLAYING_MODULES --> FINAL_DISCHARGE: All standard modules solved (4-edge discharge unlocked)
    PLAYING_MODULES --> RESULT_BOOM: Timer hits 00:00 or max strikes reached
    FINAL_DISCHARGE --> RESULT_DEFUSED: Snap boards on the required same-axis edge & polarity
    FINAL_DISCHARGE --> FINAL_DISCHARGE: Wrong edge or polarity (Strike +1 & short-circuit jolt)
    FINAL_DISCHARGE --> RESULT_BOOM: Timer hits 00:00 or max strikes reached
    RESULT_DEFUSED --> SNAP_LOBBY: Two-way NVS merge (best time & stars), ready for next level
    RESULT_BOOM --> SNAP_LOBBY: Record attempt stats & fatal-error breakdown, tap Retry
```

### 1.1 Boot Self-Test & Magnetometer Zeroing (`BOOT_ZERO`)
- **Static Baseline Calibration**: When powered on separately on a flat surface, `mosaico_mag_classifier` samples an 8-frame stability window (~`1.0 s`) to establish each board's ambient magnetic baseline. Once calibrated, amber chasing arrows pulse along all four screen borders: *"Snap any two edges together to establish tactical link."*
- **Pre-Attached Boot & Ferromagnetic Surface Fallback**:
  - If the two boards are powered on **while already magnetically attached** (causing BMM150 sensor saturation), the screen prompts: *"Strong near-field magnet detected. Separate both devices flat on the desk for 1 second to zero sensors."*
  - If a steel/ferromagnetic desk prevents baseline convergence for 3 consecutive seconds, a **Wireless Manual Pair** fallback button fades in (holding it for `1.5 s` on both boards pairs them via peak ESP-NOW RSSI, and replaces the final magnetic discharge with a synchronized cross-screen swipe latch so gameplay is never soft-locked).
  - Pressing the physical **AI Button (`GPIO7`)** at any time opens a quick overlay for audio mute or manual magnetometer re-zeroing.

### 1.2 First Magnetic Handshake, Lobby Settings & Mission Select (`SNAP_LOBBY`)
1. **Snap Handshake & Two-Way Save Merge**:
   - Upon physical contact (horizontal or vertical), `mosaico_peer_link` completes its `CLAIM → ACK → COMMIT` handshake over a fixed ESP-NOW channel, firing a crisp `80 ms` mechanical-latch haptic pulse and rendering an electric arc across the physical seam. (If one board is attached upside-down at `180°`, the lobby automatically calls `bsp_display_set_rotation()` so both screens share the same reading orientation.)
   - Within `100 ms` of pairing, both boards exchange NVS save summaries and perform a **CRDT union merge** (unlocked levels = bitwise OR; fastest clear time = `min`; star rating = `max`), guaranteeing identical progression regardless of which board each player picks up.
2. **Role Assignment & Tactical Settings (`⚙`)**:
   - By default, spatial layout assigns **Left (or Top) Board = 💣 Bomb Unit (Field Agent)** and **Right (or Bottom) Board = 📘 Expert Terminal (Manual & Hacker)**, with a one-tap **`⇄ Swap Roles`** button.
   - **Lobby Settings (persisted in NVS & synced)**:
     - **`Expert Countdown Display`**: Defaults to **`OFF (Classic Verbal Panic)`** — the Expert screen hides both the countdown clock and current strike count, forcing players to rely purely on verbal callouts! Toggling **`ON`** adds an auxiliary synced timer to the Expert top bar.
     - **`Audio Volume`** (`0% / 33% / 66% / 100%`) and **`Haptic Feedback`** (`ON / OFF`).
3. **Mission Selection & Dual Ready (`ARMED_READY`)**:
   - The **Bomb screen** scrolls through Campaign Missions `L1–L10` (showing time limit, module count, strike allowance, personal best time, and `★★★` rating) plus `Freeplay Ops`. The **Expert screen** previews mission intel (indicating whether live Hacker modules may appear, without spoiling puzzle seeds).
   - Once both players tap **`READY`**, a pulsing red-amber hazard line straddles the seam: **"PULL DEVICES APART — SEPARATION TRIGGERS DETONATOR!"**

### 1.3 Pull Apart to Start (`PLAYING_MODULES`)
- Once both boards are pulled apart and `RELEASE` remains stable for **`600 ms`** (preventing accidental micro-bounces), both speakers fire a pin-pull sound and dual-tone klaxon. The Bomb Unit deterministically generates its casing edgework and modules from the negotiated `32-bit seed`, and the **authoritative countdown begins immediately**.
- **Mid-Game Accidental Contact Guard**: If the two boards accidentally touch before all standard modules are solved, the game **does not** trigger a premature explosion or strike; instead, a yellow border banner warns: *"Standard modules active — Discharge ports locked."*
- **Dual-Board Strike Feedback**: Whenever an error occurs, both boards simultaneously emit a sharp buzzer burst and haptic jolt (alerting the Expert that a strike just happened, though in default Classic mode the Expert still must ask how much time and how many strikes remain).

### 1.4 Finale: Four-Edge Magnetic Discharge (`FINAL_DISCHARGE`)
- The instant the final standard module turns green (if `< 15.0 s` remains, an **Emergency Core Buffer** tops the clock up to `15.0 s` so physical docking is never physically impossible, while true elapsed time is still tracked for speedrun records):
  - The Bomb Unit enters **"CORE OVERLOAD — AWAITING MAGNETIC DISCHARGE"** with an accelerating heartbeat motor pulse and a glowing Core Overload Color (**Red / White / Violet**).
  - The Bomb player shouts the **current Strike count + Core Color** (plus battery parity in Master levels); the Expert checks the `[⚡ Discharge]` tab to determine the exact **same-axis docking edge and polarity** (`4` normal `0°` orientations, plus `4` inverted `180°` reverse-polarity orientations in late-game missions).
- **Physical Snap Adjudication**:
  - **Correct Edge & Polarity**: High-voltage blue plasma surges out of the Bomb screen, **crosses the physical bezel seam**, and drains into the Expert screen's grounding capacitor! The timer freezes, haptics wind down smoothly, and both speakers play a victory chord → **`RESULT_DEFUSED`**.
  - **Wrong Edge or Reversed Polarity**: Red short-circuit sparks erupt across the seam, adding **1 Strike**! If strike allowance remains, the screens flash *"POLARITY MISMATCH! DETACH & RE-DOCK!"* for a frantic rescue; if max strikes are reached, the bomb detonates across both displays → **`RESULT_BOOM`**.

### 1.5 Cross-Screen Debrief & Time Records (`RESULT`)
- Because both boards are physically docked at the end of a round, the debrief forms a seamless `960×480` (or `480×960`) dual-screen report (visible on both units regardless of the Expert Timer setting):
  - **Bomb Screen**: Outcome banner, **net clear time accurate to `0.01 s`** (e.g., `01:14.38`), remaining clock, strikes taken, `★–★★★` rating (**3 Stars**: 0 strikes & ≥30% time left; **2 Stars**: ≤1 strike; **1 Star**: cleared), and a flashing **`NEW RECORD! (-03.42s)`** badge when beaten.
  - **Expert Screen**: **Per-module split times bar chart**; on failure, highlights the **fatal module and exact rule/solution** for instant post-game banter and learning.
- While still snapped together, tapping **`Next Mission`** or **`Retry`** jumps straight back to `ARMED_READY`—**just pull the boards apart again to launch the next round!**

---

## 2. Dual 480×480 Rounded-Corner Display UI & Ergonomics

ESP-Mosaico's `480×480` display features prominent physical rounded-corner masks. All layouts enforce:
- **Corner Safe-Zone Exclusions**: No text, timers, or touch targets inside the four `48×48 px` corners; top and bottom bars constrain active content within `X: 52..428` (`376 px` width).
- **Fat-Finger-Proof Hitboxes**: Every interactive control is **`≥ 72×52 px`**.

### 2.1 Bomb Unit UI (Armored Charcoal `#0D1117` · Two-Level Anti-Misfire Zoom)
- **Persistent Top HUD**:
  - Row 1 (Edgework Strip): `[SN: S31-8A3]` | `[🔋×3]` | `[IND: FRK●]` — visible in both overview and module views.
  - Row 2 (Lifeline): Large 7-segment red countdown `01:38.4` on the left; strike LEDs `[✕][○][○]` on the right.
- **Workspace (Two-Level Zoom)**:
  - **2×2 Deck Overview**: Shows 2–4 module cards with status LEDs (Red = Armed, Green = Disarmed, Cyan = Hacker Linked). **Tapping a card in Overview only zooms into that module—it never cuts a wire or presses a puzzle button.**
  - **Full-Screen Module Focus**: Expands the active module to `440×310 px` with a `< Deck` back button at `(48, 50)`. Solving a module flashes green for `0.4 s` and **auto-returns to the 2×2 Overview**.

### 2.2 Expert Terminal UI (Blueprint Navy `#0B1D2E` · Dual "Manual + Hacker" Deck)

```text
+--------------------------------------------------+
|   LINK ● ONLINE   | [📘 MANUAL] [💻 HACK●] [⚡VENT] | <- Top Bar: No timer by default!
|--------------------------------------------------|    3 top-level tactical mode pills
|                                                  |
|        (Central 440×330 px Crisp Canvas)         | <- 📘 MANUAL: High-contrast logic cards
|                                                  |       & tap-to-mark Rune grid
|   When Bomb opens a Hacker module, [💻 HACK●]     |    💻 HACK: Live ESP-NOW control link!
|   pulses green without forcibly stealing focus   |       Remote Gate holds & X-axis slider
|                                                  |
|--------------------------------------------------|
|    [✂ WIRES]   [❖ RUNES]   [⏺ GRAV]   [〰 MORSE] | <- Bottom Sub-Tabs (90–180px wide
+--------------------------------------------------+    for effortless one-thumb switching)
```

---

## 3. Six Core Modules + Finale Discharge Rules (100% Deterministic Unique Solutions)

Every puzzle is seeded deterministically with exhaustive fallback branches so **every generated instance has exactly one valid solution**.

### Group A: Classic Verbal & Sensor Modules (`📘 MANUAL`)

#### 1. ✂ High-Voltage Wires (Color Callouts & Edgework Logic)
- **Interaction**: 3–5 colored wires (`Red / Blue / Yellow / White / Black`), numbered `1..N` top-to-bottom. **Swipe horizontally across a wire** in Focus View to sever it (`60 ms` crisp motor snap).
- **Rules**:
  - **3 Wires**: (1) No Red → cut 2nd; (2) Last wire is White → cut last; (3) ≥2 Blue → cut last Blue; (4) Otherwise → cut last.
  - **4 Wires**: (1) ≥2 Red & **last digit of SN is odd** → cut last Red; (2) Last wire is Yellow & no Red → cut 1st; (3) Exactly 1 Blue → cut 1st; (4) ≥2 Yellow → cut last; (5) Otherwise → cut 2nd.
  - **5 Wires**: (1) Last wire is Black & **last digit of SN is odd** → cut 4th; (2) Exactly 1 Red & ≥2 Yellow → cut 1st; (3) No Black → cut 2nd; (4) Otherwise → cut 1st.

#### 2. ❖ Ancient Runes (Abstract Symbol Communication)
- **Interaction**: 18 custom vector geometric glyphs arranged in **5 columns × 6 glyphs** on the Expert screen. The Bomb displays a `2×2` keypad of 4 glyphs guaranteed to co-occur in **only one column**.
- **Expert Scratchpad**: Tapping glyphs on the Expert screen highlights them in green; once 4 are marked, their matching column header lights up automatically. The Bomb player must press the 4 buttons in **top-to-bottom** column order.

#### 3. ⏺ Gravity Core Button (Timed Release × BMI270 Tilt Lock)
> With the Expert's timer hidden by default, the Expert calls out the required tilt posture and target digit while the Bomb player tilts the physical board to trap a mercury bubble and watches the ticking clock alone!
- **Step 1 (Tap vs. Hold)**: Button color (`Red / Blue / Yellow / White`) + label (`DETONATE / HOLD / ABORT / VENT`):
  - If **Batteries ≥ 2 & label is `DETONATE`**, OR **Red button labeled `HOLD`** → **Tap and release immediately** (solved!).
  - Otherwise → **Press and hold**; a colored **Light Strip** illuminates around the rim (`Blue / Yellow / Green / White`).
- **Step 2 (IMU Tilt Lock + Digit Release)**: While keeping a finger held on the button, tilt the physical Mosaico board until the on-screen mercury bubble locks into the green target slot, then release when any digit of the `MM:SS` countdown displays the required number:
  - **Blue Strip**: Tilt **Left ≥ 28°** + release when timer shows **`4`**.
  - **Yellow Strip**: Tilt **Right ≥ 28°** + release when timer shows **`5`**.
  - **Green Strip**: Tilt **Upright / Forward ≥ 40°** + release when timer shows **`2`**.
  - **White Strip**: Keep **Flat (screen up ±15°)** + release when timer shows **`1`**.

#### 4. 〰 Haptic Resonator (Motor Tactile Morse)
- **Interaction**: Tapping **`FEEL PULSE`** drives a 3-beat tactile vibration pattern through the onboard motor (Short `·` = `140 ms`, Long `—` = `420 ms`, inter-beat gap = `180 ms` — a 3:1 ratio tuned to overcome motor spin-up inertia; repeatable indefinitely with no visual duration spoiler).
- **Decoding**: Base frequency band (`1–8`): `···`=1, `··—`=2, `·—·`=3, `·——`=4, `—··`=5, `—·—`=6, `——·`=7, `———`=8. Offset modifiers: if `FRK` is **lit**, `+1`; if Serial Number contains a **vowel (`A/E/I/O/U`)**, `+1` (wrapping `1–8`). Dial the slider to the final band and tap **`LOCK`**.

---

### Group B: Live Two-Way Co-op Modules Inspired by *Operation: Tango* (`💻 HACK`)

Powered by `20 Hz` ESP-NOW state synchronization, the Expert directly manipulates live bomb hardware!

#### 5. 🕸 Laser Firewall (Hacker Sees Hidden Walls & Holds Remote Gates × Agent Dodges Patrol Lasers)
*Fuses KTANE's invisible maze with Operation: Tango's signature "Hacker manipulates security doors while Agent dodges patrols":*
- **Bomb Unit (Field Agent View)**: Displays a `5×5` circuit grid, the player's **blue node**, the **green target core**, 2 coordinate beacons, **sweeping red patrol lasers**, and 2 locked **yellow electronic gates (Gate A / Gate B)**—but **zero invisible firewall walls**! Moving into a hidden wall or red laser costs 1 Strike.
- **Expert Terminal (Hacker View)**: Under `[💻 HACK -> 🕸 FIREWALL]`, selecting the matching beacon loads the blueprint showing **all hidden walls and Gate A/B positions**, while **hiding the Agent's live position and patrol lasers**. Two live override controls sit below: **`HOLD TO OPEN GATE A`** and **`HOLD TO OPEN GATE B`** (holding transmits a live ESP-NOW override opening that gate on the Bomb for up to `3.0 s`, followed by a `2.0 s` thermal cooldown).
- **Co-op Climax**: The Agent calls out grid coordinates (`"At B2!"`), the Expert navigates them around hidden walls to Gate B, and the Agent watches the sweeping laser: **"Laser just passed—OPEN GATE B NOW!"** The Expert holds the override button, the gate opens instantaneously on the Bomb screen, and the Agent dashes into the core!

#### 6. 🎛 Dual-Core Sync Lock (Split-Axis Hazard Evasion + "3-2-1" Simultaneous Trigger)
*Captures Operation: Tango's classic split-axis alignment, "Do Not Align" hazard zones, and synchronized dual-player countdown triggers:*
- **Shared Cross-Device Reticle**: Both boards steer a single live 2D reticle `(X, Y)`:
  - **Bomb Unit** controls **only the vertical Y-axis fader (`0–100`)** and sees the live reticle plus **3 red Overload Hazard Zones** (touching a red zone triggers a Strike and bounces the reticle back), **without seeing the green target box**.
  - **Expert Terminal** (`[💻 HACK -> 🎛 SYNC LOCK]`) controls **only the horizontal X-axis fader (`0–100`)** and sees the live reticle plus the **green Target Lock Box**, **without seeing the 3 red Hazard Zones**.
- **Co-op Climax**:
  1. **Verbal Hazard Routing**: *"Stop sliding right! There's a huge red mine at center-right—hold still while I pull Y all the way up to clear it, okay NOW push right!"*
  2. **"3-2-1" Dual Trigger**: Once the reticle sits inside the green target box, both players count down aloud—**"Three, two, one, LOCK!"**—and must press **`⚡ SYNC LOCK`** on their respective screens **within a `650 ms` window**! (Mismatched timing does *not* cost a Strike—it displays the exact millisecond delta so players can laugh and re-count; only hitting red hazards costs a Strike.)

---

### Finale Module: ⚡ Four-Edge Magnetic Discharge (`[⚡ VENT]`)
- Strictly aligned with `mosaico_topology` physical same-axis docking rules (`LEFT/RIGHT` horizontal seams and `TOP/BOTTOM` vertical seams; orthogonal 90° T-seams are physically unsupported by the board magnets and session handshake):
  - **Core Overload Color (`Red / White / Violet`)** × **Current Strikes (`0` vs. `≥1`)** maps via a `3×2` diagram on the Expert `[⚡ VENT]` tab to the required target side (`Attach Expert to Bomb's TOP / BOTTOM / LEFT / RIGHT`).
  - **Missions L1–L7** always use **Normal Polarity (`0°` upright alignment)**.
  - **Missions L8–L10** introduce **Reverse Polarity (`180°`)**: if the **Battery count is odd**, the Expert must rotate their board **180° upside-down** and snap same-named edges together (e.g., `BOMB.RIGHT ↔ EXPERT.RIGHT, rot=180°`).

---

## 4. Three-Chapter 10-Mission Campaign + Freeplay Ops

| Chapter | Level | Codename | Timer | Max Strikes | Module Loadout | Finale Discharge | Progression Focus |
| :---: | :---: | :--- | :---: | :---: | :--- | :--- | :--- |
| **Ch. 1**<br>Classic<br>Defusal | **L1** | **Wire Rookie** | `120s` | 3 | 2: `3-Wire` + `4-Wire` | Normal `0°` (4 sides) | Pull-to-start ritual, verbal timer callouts & snap discharge |
| | **L2** | **Rune Whisper** | `120s` | 3 | 2: `4-Wire` + `Ancient Runes` | Normal `0°` | Abstract glyph description & Expert tap-to-mark grid |
| | **L3** | **Tactile Pulse** | `135s` | 3 | 2: `Gravity Button` + `Haptic Morse` | Normal `0°` | IMU tilt + solo clock release & 3-beat motor Morse |
| **Ch. 2**<br>Tango<br>Protocol | **L4** | **Firewall Breach** | `150s` | 3 | 2: `Wires` + **`🕸 Laser Firewall`** | Normal `0°` | First live Hacker link: wall navigation & remote gate holds |
| | **L5** | **Phase Tandem** | `150s` | 3 | 2: `Ancient Runes` + **`🎛 Sync Lock`** | Normal `0°` | Split-axis mine evasion & first "3-2-1" simultaneous trigger |
| | **L6** | **Hybrid Ops** | `165s` | 3 | 3: `Gravity` + `Morse` + **`🕸 Firewall`** | Normal `0°` | Expert switches fluidly between Manual cards & Hacker controls |
| | **L7** | **Operation Tango** | `165s` | 3 | 3: `5-Wire` + **`🕸 Firewall`** + **`🎛 Sync Lock`** | Normal `0°` | High-tempo dual live-co-op showcase mission |
| **Ch. 3**<br>Master<br>Specialist | **L8** | **Full Grid Crisis** | `180s` | **2** | **4 (Full Deck)**: 2 Manual + 2 Hacker | **Includes `180°` Reverse** | Full 2×2 bomb deck + debut of 180° inverted magnetic docking |
| | **L9** | **Critical Mass** | `150s` | **2** | **4 (Full Deck)**: `Runes`+`Grav`+`Firewall`+`Sync` | **Includes `180°` Reverse** | Four high-coordination modules under tight clock pressure |
| | **L10** | **Zero-Fault Legend** | `125s` | **1 (0 Faults)** | **4 (Full Deck)**: High-density randomized mix | **Includes `180°` Reverse** | Ultimate exam: any single mistake or wrong snap detonates |
| **Sandbox** | **∞** | **Custom / Seeded** | Custom | Custom | Custom pool (2–4 modules) or 4-char shared seed | Toggleable `180°` | Unlocks after L5 for competitive speedrun rematches |

---

## 5. Comprehensive Self-Audit Report (Rounds 1 & 2 Closed-Loop Fixes)

Every hardware, RF protocol, and human-factors edge case was audited against the ESP-Mosaico BSP source code and asymmetric co-op pitfalls before finalizing this specification:

| Audit ID | Identified Risk / Edge Case | Closed-Loop Design Mitigation |
| :---: | :--- | :--- |
| **A-01**<br>*(Same-Axis Hardware Rule)* | Designing a 90° orthogonal T-snap (e.g., `TOP` to `RIGHT`) would fail on hardware because `mosaico_topology` and magnet polarity strictly admit **same-axis seams only**. | Finale discharge exclusively uses the **8 valid same-axis poses** (`LEFT/RIGHT` & `TOP/BOTTOM` at `0°` or `180°`), 100% natively supported by `mosaico_peer_session`. |
| **A-02**<br>*(Boot Magnet Saturation)* | Booting two boards while already snapped together saturates BMM150 sensors (`CAL FAILED`), preventing baseline calibration. | Added `BOOT_ZERO` separation prompt plus a **1.5s wireless manual-pair + cross-screen swipe fallback** for steel/ferromagnetic desks. |
| **A-03**<br>*(Clock Drift Split-Brain)* | Independent timers after separation could diverge at `00:00.2`, causing one board to show Defused while the other explodes. | **Bomb Unit is the Single Authoritative Host**, broadcasting `5 Hz` remaining-ms heartbeats and solely adjudicating wins, timeouts, and strikes. |
| **A-04**<br>*(Fragmented Records)* | Storing best times only on the Bomb board loses progress when players swap boards or dock left/right differently next session. | Automatic **two-way CRDT union merge** of NVS save profiles on every lobby snap (`PAIRED`) and post-round debrief (`RESULT`). |
| **A-05**<br>*(Corner Mask & Misfires)* | Physical rounded display corners clip corner HUDs; cramming 4 live modules onto `480×480` causes accidental wire cuts. | Enforced `48×48 px` corner safe zones, **read-only `2×2` overview → full-screen focus zoom**, and horizontal swipe-to-cut wire confirmation. |
| **A-06**<br>*(Motor Spin-Up Blur)* | `30–50 ms` motor mechanical inertia blurs short Morse pulses (`50 ms` vs `100 ms`) into indistinguishable buzzes. | Tuned Haptic Morse to **`140 ms` dot vs. `420 ms` dash (3:1 ratio)** with `180 ms` gaps and unlimited replay. |
| **A-07**<br>*(IMU Tilt & Latency)* | Natural handheld viewing angle (~`25°`) triggers false tilts; wireless round-trip would ruin split-second digit releases. | Defined 4 wide, distinct tilt quadrants with a **live visual mercury bubble slot**; digit-release checks run **locally on the Bomb Unit** at zero network latency. |
| **A-08**<br>*(1-Second Finale Frustration)* | Solving the last module with `1.2 s` left leaves zero physical time to pick up and snap the boards together. | Entering `FINAL_DISCHARGE` with `< 15.0 s` triggers an **Emergency Core Buffer** topping the countdown to `15.0 s` (true elapsed time is still logged). |
| **B-01**<br>*(Eliminating Tango Desync)* | *Operation: Tango*'s #1 player complaint is network desync breaking puzzles; ESP-NOW packets can drop under interference. | **Zero-Delta Idempotent Snapshots**: Live modules transmit **absolute state** at `20 Hz` (`slider_x = 640`, `gate_b_hold = 1`), never relative `+dx` deltas. Bomb computes authoritative collisions and echoes `(X, Y)` back—even 5 dropped packets self-heal within `50 ms`. |
| **B-02**<br>*(Human Sync Tolerance)* | Acoustic delay and wireless jitter during a verbal "3-2-1, LOCK!" countdown make tight `<150 ms` windows frustrating. | Set dual-trigger lock window to a responsive **`±650 ms`** adjudicated on the Bomb timeline; missed syncs **do not cost a Strike** and display the ms delta for instant retry. |
| **B-03**<br>*(Gate Closing Soft-Lock)* | In `Laser Firewall`, if a remote gate closes while the Agent stands inside the doorway tile, the player could get stuck. | Gate closure safely **pushes an occupying player back to their entry tile** with a bounce sound (no Strike unless swept by a patrol laser). |
| **B-04**<br>*(Blind Link Awareness)* | With the Expert's countdown hidden by default, walking out of RF range during a Hacker module could look like a frozen UI. | Persistent **`LINK ● ONLINE`** heartbeat indicator on the Expert top bar turns amber (`⚠ SIGNAL LOST — MOVE CLOSER`) if silent `> 800 ms`, auto-resyncing in `50 ms`. |
| **B-05**<br>*(Non-Intrusive Focus)* | Forcibly switching the Expert screen whenever the Bomb opens a Hacker module would interrupt an Expert mid-sentence reading wire rules. | Non-intrusive notification: `[💻 HACK●]` pulses green with a `30 ms` micro-tap haptic cue, letting the Expert switch tabs when ready. |

---

## 6. Workspace Implementation Blueprint

1. **Project Scaffolding**: Initialize `esp-mosaico-vibe/projects/snap_defuse` via `python mosaico.py game create snap_defuse` on **Raylib Lite Engine**, preserving the retained Vibe Mode (Recovery ABI 2) partition prefix and ESP-Iris OTA compatibility.
2. **Modular Architecture**:
   - `components/app_game/`: Pure C deterministic state machine, seeded puzzle generator, 6+1 module engines, idempotent sync model, and NVS CRDT profile merger—100% testable via native host unit tests.
   - `components/app_peer/`: Wraps `mosaico_mag_classifier` + `mosaico_network` / ESP-NOW `20 Hz` live frames on hardware, paired with a desktop dual-board mock harness for simulator testing.
   - `components/app_game_runtime/`: `480×480` RGB565 vector tactical rendering, corner-safe HUDs, BMI270 tilt filtering, haptic pulse sequencer, and synthesized multi-tone audio cues.
3. **Validation Workflow**: Interactive & headless verification in `python mosaico.py game sim` across all 10 missions and both roles → `--target iris` bundle build → safe deployment to both physical ESP-Mosaico boards via `python mosaico.py iris system-update` for hardware acceptance.
