# CNC Anodized Aluminum Enclosure — ESP32-S3-Touch-AMOLED-2.16

Parametric CAD design replacing the stock plastic housing with a **CNC 6061-T6 anodized aluminum unibody frame** + **flush RF-transparent non-metal backplate** (preserving full 2.4 GHz WiFi/BLE performance even at `WIFI_POWER_11dBm`).

## Output Files (`cad/out/`)

| File | Qty | Recommended Material / Process | Est. Weight |
|---|---:|---|---:|
| `alu_frame.step` / `.stl` | 1 | **6061-T6 Aluminum**, CNC milled, bead-blasted (180–220 grit), anodized (space gray / black / natural silver) | ~20 g |
| `backplate.step` / `.stl` | 1 | **Frosted Black PC / Acrylic / POM / FR4** (2.5 mm thick, CNC or laser-cut + countersunk) — **must be non-metal** for WiFi/BLE antenna transparency | ~5 g |
| `button_cap.step` / `.stl` | 3 | **6061-T6 Aluminum**, CNC turned/milled, bead-blasted + anodized (matching or accent color) | ~0.3 g × 3 |
| `enclosure_assembly.step` | — | Full 3-part assembly for reference / CAD inspection | ~26 g total |

## CNC Ordering Notes (e.g. JLCPCB CNC / Taobao CNC)

1. **Threads**: The 4 corner bosses in `alu_frame.step` have Ø1.60 mm pilot holes (`depth 5.5 mm`). Request **M2 × 0.4 tapping (depth 5 mm)** on all 4 holes.
2. **Tolerance**: Standard ISO 2768-mK (±0.1 mm) is sufficient; key clearances are already built into the model:
   - Display glass pocket: `43.60 × 43.60 mm` (`+0.15 mm` per side over `43.30 mm` glass)
   - Button holes: `Ø5.60 mm` vs `Ø5.30 mm` caps (`0.15 mm` radial clearance)
   - Backplate recess: `41.80 × 41.80 mm` vs `41.40 × 41.40 mm` backplate (`0.20 mm` per side)
3. **Surface finish**: 180#–220# glass-bead blast + Type II anodizing. Avoid thick hard anodizing (Type III) on the button bores/caps unless you increase radial clearance by +0.05 mm.
4. **Prototype first (recommended)**: Print `alu_frame.stl`, `backplate.stl`, and `button_cap.stl` (×3) in SLA resin or MJF nylon first (~¥20) to verify button click feel, USB-C plug clearance, and screen seating before ordering CNC aluminum.

## Hardware BOM & Assembly

- **Screws**: 4 × `M2 × 5 mm` (or `M2 × 6 mm`) flat-head / countersunk hex socket screws (black stainless steel).
- **Screen adhesive**: `0.2 mm` thin 3M double-sided tape (e.g. 3M 300LSE or 9495LE) cut into 1 mm strips around the front glass ledge — holds the glass securely and electrically insulates the capacitive touch bezel from the aluminum frame.
- **Battery / PCB cushion**: Thin `1.0–1.5 mm` EVA/PORON foam pad between the lithium battery and the inside of the backplate to gently seat the PCB and battery with zero rattle.

### Assembly Order
1. Drop the **3 button caps** into the `+Y` wall counterbores from inside the frame.
2. Apply thin 3M tape strips along the front glass ledge, feed the AMOLED FPC carefully, and seat the **AMOLED + glass** into the front pocket.
3. Seat the **PCB** into the internal cavity (aligning USB-C, TF slot, and the 3 tactile switches).
4. Place the **speaker** (facing the `+X` grille) and **battery** with a thin foam cushion behind it.
5. Install the **RF-transparent backplate** flush into the rear recess and fasten with the **4 × M2 screws**.
6. Run `tools/link_probe.py` after assembly to confirm WiFi RSSI and TLS latency match baseline.

## Regenerating / Customizing

Edit the top-level parameters in `cad/enclosure.py` and run:

```bash
python3 cad/enclosure.py
```
