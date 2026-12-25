"""
Parametric CNC Aluminum + RF-Transparent Backplate Enclosure
for Waveshare ESP32-S3-Touch-AMOLED-2.16.

Coordinate system matches the official Waveshare STEP assembly:
  - X: [-23, +23] (46.0 mm); -X = TF card side, +X = Speaker grille side
  - Y: [-23, +23] (46.0 mm); -Y = USB-C side, +Y = 3-button side
  - Z: [-18.65, +3.85] (22.5 mm); +Z = Display front, -Z = Backplate

Parts generated:
  1. alu_frame.step / .stl      — 6061-T6 CNC anodized aluminum unibody frame
  2. backplate.step / .stl      — 2.5mm RF-transparent PC/acrylic/POM backplate
  3. button_cap.step / .stl     — CNC anodized aluminum button cap (qty 3)
  4. enclosure_asm.step         — Complete 3-part assembly
"""

import os
import cadquery as cq

# =============================================================================
# Parametric Dimensions (mm) — aligned with official STEP & DXF
# =============================================================================
OUTER_W = 46.00
OUTER_H = 46.00
OUTER_R = 5.80
OUTER_CHAMFER = 0.50

Z_FRONT = 3.85       # Front bezel top face (+0.60mm lip above glass Z=3.25)
Z_BACK = -18.65      # Back flush face (total thickness = 22.50mm)
TOTAL_T = Z_FRONT - Z_BACK

# Display glass pocket (glass OD = 43.30x43.30, R4.70, Z=[0.55, 3.25])
GLASS_POCKET_W = 43.60   # +0.15mm clearance per side
GLASS_POCKET_H = 43.60
GLASS_POCKET_R = 4.85
Z_GLASS_SEAT = 0.55      # Support ledge for 3M adhesive + capacitive isolation

# Through-window under glass (leaves >=1.2mm 3M adhesive ledge on all 4 sides)
SCREEN_WIN_X_MIN = -20.60
SCREEN_WIN_X_MAX = 20.30
SCREEN_WIN_Y_MIN = -20.25
SCREEN_WIN_Y_MAX = 20.25

# Main internal electronics cavity (PCB: X=[-20.51,20.51], Y=[-20.96,19.26])
# -X side opens to -21.55 below Z=-0.20 to clear the AMOLED FPC ribbon (-21.47)
CAV_X_MIN = -21.55
CAV_X_MAX = 20.95
CAV_Y_MIN = -21.30   # Leaves 1.70mm wall on USB-C (-Y) side
CAV_Y_MAX = 19.75    # Leaves 3.25mm wall on Button (+Y) side
CAV_R = 3.60

# Flush backplate recess (non-metal RF-transparent window)
BP_RECESS_W = 41.80
BP_RECESS_H = 41.80
BP_RECESS_R = 4.00
BP_THICK = 2.50
Z_BP_SEAT = Z_BACK + BP_THICK  # -16.15

BP_CLEARANCE = 0.20
BP_W = BP_RECESS_W - 2 * BP_CLEARANCE  # 41.40
BP_H = BP_RECESS_H - 2 * BP_CLEARANCE  # 41.40
BP_R = BP_RECESS_R - BP_CLEARANCE      # 3.80

# Corner M2 screw bosses (behind PCB/components: Z=[-16.15, -9.00])
# Matches official 37.00 x 34.00 mm screw pattern
SCREW_X = 18.50      # span = 37.00
SCREW_Y = 17.00      # span = 34.00
Z_BOSS_TOP = -9.00   # Clears deepest component (Z=-8.28) by 0.72mm
BOSS_OD = 5.40
M2_TAP_D = 1.60      # Tap M2x0.4
M2_TAP_DEPTH = 5.50
M2_CLEAR_D = 2.20
M2_CSINK_D = 4.20
M2_CSINK_DEPTH = 1.30

# Side Cutouts
# 1. USB-C (-Y face)
USB_X = 0.00
USB_Z = -4.77
USB_W = 10.20
USB_H = 4.40

# 2. 3 Buttons (+Y face)
BTN_XS = [-10.00, 0.00, 10.00]
BTN_Z = -5.75
BTN_HOLE_D = 5.60
BTN_CBORE_D = 7.00       # Internal retention step inside +Y wall
BTN_CBORE_DEPTH = 1.30   # From Y=19.75 to Y=21.05

# Button cap dimensions
CAP_STEM_D = 5.30
CAP_FLANGE_D = 6.60
CAP_FLANGE_T = 1.10
CAP_PROTRUSION = 1.00    # Sticks out 1.0mm past Y=+23.00

# 3. TF Card slot (-X face)
TF_Y = 1.52
TF_Z = -4.25
TF_W = 13.20
TF_H = 2.40

# 4. Dual Microphones (-X and +X faces)
MIC_Y = 12.24
MIC_Z = -4.10
MIC_D = 1.50

# 5. Speaker grille (+X face) — 6 graduated slots (CNC-friendly 1.2mm width)
SPK_Z = -11.30
SPK_SLOTS = [
    (-5.0, 2.4),
    (-3.0, 5.5),
    (-1.0, 3.8),
    ( 1.0, 7.5),
    ( 3.0, 5.0),
    ( 5.0, 2.4),
]
SPK_SLOT_W = 1.20


def build_alu_frame() -> cq.Workplane:
    """Build the CNC 6061-T6 aluminum main frame."""
    # 1. Outer block with R5.80 corners
    frame = (
        cq.Workplane("XY")
        .workplane(offset=Z_BACK)
        .rect(OUTER_W, OUTER_H)
        .extrude(TOTAL_T)
        .edges("|Z")
        .fillet(OUTER_R)
    )

    # Outer front & back decorative C0.5 chamfers
    frame = frame.faces(">Z").edges().chamfer(OUTER_CHAMFER)
    frame = frame.faces("<Z").edges().chamfer(OUTER_CHAMFER)

    # 2. Front glass pocket (from Z_FRONT down to Z_GLASS_SEAT)
    glass_pocket = (
        cq.Workplane("XY")
        .workplane(offset=Z_GLASS_SEAT)
        .rect(GLASS_POCKET_W, GLASS_POCKET_H)
        .extrude(Z_FRONT - Z_GLASS_SEAT + 1.0)
        .edges("|Z")
        .fillet(GLASS_POCKET_R)
    )
    frame = frame.cut(glass_pocket)

    # 3. AMOLED module through-opening under the glass ledge
    win_w = SCREEN_WIN_X_MAX - SCREEN_WIN_X_MIN
    win_h = SCREEN_WIN_Y_MAX - SCREEN_WIN_Y_MIN
    win_cx = (SCREEN_WIN_X_MAX + SCREEN_WIN_X_MIN) / 2.0
    win_cy = (SCREEN_WIN_Y_MAX + SCREEN_WIN_Y_MIN) / 2.0
    screen_win = (
        cq.Workplane("XY")
        .workplane(offset=Z_BP_SEAT)
        .center(win_cx, win_cy)
        .rect(win_w, win_h)
        .extrude(Z_GLASS_SEAT - Z_BP_SEAT + 0.5)
        .edges("|Z")
        .fillet(3.2)
    )
    frame = frame.cut(screen_win)

    # 4. Main PCB & component cavity (below Z=-0.10 down to Z_BP_SEAT)
    cav_w = CAV_X_MAX - CAV_X_MIN
    cav_h = CAV_Y_MAX - CAV_Y_MIN
    cav_cx = (CAV_X_MAX + CAV_X_MIN) / 2.0
    cav_cy = (CAV_Y_MAX + CAV_Y_MIN) / 2.0
    cavity = (
        cq.Workplane("XY")
        .workplane(offset=Z_BP_SEAT)
        .center(cav_cx, cav_cy)
        .rect(cav_w, cav_h)
        .extrude(-0.10 - Z_BP_SEAT)
        .edges("|Z")
        .fillet(CAV_R)
    )
    frame = frame.cut(cavity)

    # 5. Backplate flush recess (from Z_BACK up to Z_BP_SEAT)
    bp_recess = (
        cq.Workplane("XY")
        .workplane(offset=Z_BACK - 0.5)
        .rect(BP_RECESS_W, BP_RECESS_H)
        .extrude(BP_THICK + 0.5)
        .edges("|Z")
        .fillet(BP_RECESS_R)
    )
    frame = frame.cut(bp_recess)

    # 6. Four corner M2 screw bosses (anchored to walls, Z=[Z_BP_SEAT, Z_BOSS_TOP])
    boss_h = Z_BOSS_TOP - Z_BP_SEAT
    for sx in (-SCREW_X, SCREW_X):
        for sy in (-SCREW_Y, SCREW_Y):
            # Boss cylinder + gusset tie-in to nearest outer walls
            boss = (
                cq.Workplane("XY")
                .workplane(offset=Z_BP_SEAT)
                .center(sx, sy)
                .circle(BOSS_OD / 2.0)
                .extrude(boss_h)
            )
            # Connect boss smoothly to nearest X and Y walls for CNC rigidity
            wx = (CAV_X_MAX if sx > 0 else CAV_X_MIN)
            wy = (CAV_Y_MAX if sy > 0 else CAV_Y_MIN)
            gx_cx = (sx + wx) / 2.0
            gx_w = abs(wx - sx) + 0.8
            gy_cy = (sy + wy) / 2.0
            gy_h = abs(wy - sy) + 0.8
            gusset_x = (
                cq.Workplane("XY")
                .workplane(offset=Z_BP_SEAT)
                .center(gx_cx, sy)
                .rect(gx_w, BOSS_OD)
                .extrude(boss_h)
            )
            gusset_y = (
                cq.Workplane("XY")
                .workplane(offset=Z_BP_SEAT)
                .center(sx, gy_cy)
                .rect(BOSS_OD, gy_h)
                .extrude(boss_h)
            )
            frame = frame.union(boss).union(gusset_x).union(gusset_y)

    # Trim any gusset overhang outside the outer profile just in case
    outer_clip = (
        cq.Workplane("XY")
        .workplane(offset=Z_BACK)
        .rect(OUTER_W, OUTER_H)
        .extrude(TOTAL_T)
        .edges("|Z")
        .fillet(OUTER_R)
    )
    frame = frame.intersect(outer_clip)

    # Drill M2 tap holes in the 4 corner bosses
    for sx in (-SCREW_X, SCREW_X):
        for sy in (-SCREW_Y, SCREW_Y):
            hole = (
                cq.Workplane("XY")
                .workplane(offset=Z_BP_SEAT - 0.1)
                .center(sx, sy)
                .circle(M2_TAP_D / 2.0)
                .extrude(M2_TAP_DEPTH + 0.1)
            )
            frame = frame.cut(hole)

    # 7. Side cutouts
    # 7a. USB-C slot (-Y face)
    usb_cut = (
        cq.Workplane("XZ")
        .workplane(offset=OUTER_H / 2.0 + 1.0)  # XZ normal is -Y -> +offset goes to -Y
        .center(USB_X, USB_Z)
        .slot2D(USB_W, USB_H, angle=0)
        .extrude(-(OUTER_H / 2.0 - abs(CAV_Y_MIN) + 2.5))
    )
    frame = frame.cut(usb_cut)

    # 7b. 3 Button through-holes + internal counterbores (+Y face)
    for bx in BTN_XS:
        # Through hole
        btn_hole = (
            cq.Workplane("XZ")
            .workplane(offset=-(OUTER_H / 2.0 + 1.0))  # -offset in XZ goes to +Y
            .center(bx, BTN_Z)
            .circle(BTN_HOLE_D / 2.0)
            .extrude(OUTER_H / 2.0 - CAV_Y_MAX + 2.5)
        )
        # Internal retention counterbore (Y from CAV_Y_MAX to CAV_Y_MAX + BTN_CBORE_DEPTH)
        btn_cbore = (
            cq.Workplane("XZ")
            .workplane(offset=-(CAV_Y_MAX - 0.5))
            .center(bx, BTN_Z)
            .circle(BTN_CBORE_D / 2.0)
            .extrude(-(BTN_CBORE_DEPTH + 0.5))
        )
        frame = frame.cut(btn_hole).cut(btn_cbore)

    # 7c. TF Card slot (-X face)
    tf_cut = (
        cq.Workplane("YZ")
        .workplane(offset=-(OUTER_W / 2.0 + 1.0))
        .center(TF_Y, TF_Z)
        .slot2D(TF_W, TF_H, angle=0)
        .extrude(OUTER_W / 2.0 - abs(CAV_X_MIN) + 2.5)
    )
    frame = frame.cut(tf_cut)

    # 7d. Dual Microphone holes (-X and +X faces)
    mic_left = (
        cq.Workplane("YZ")
        .workplane(offset=-(OUTER_W / 2.0 + 1.0))
        .center(MIC_Y, MIC_Z)
        .circle(MIC_D / 2.0)
        .extrude(OUTER_W / 2.0 - abs(CAV_X_MIN) + 2.5)
    )
    mic_right = (
        cq.Workplane("YZ")
        .workplane(offset=OUTER_W / 2.0 + 1.0)
        .center(MIC_Y, MIC_Z)
        .circle(MIC_D / 2.0)
        .extrude(-(OUTER_W / 2.0 - CAV_X_MAX + 2.5))
    )
    frame = frame.cut(mic_left).cut(mic_right)

    # 7e. Speaker grille (+X face)
    for sy_off, slen in SPK_SLOTS:
        slot = (
            cq.Workplane("YZ")
            .workplane(offset=OUTER_W / 2.0 + 1.0)
            .center(sy_off, SPK_Z)
            .slot2D(slen, SPK_SLOT_W, angle=90)
            .extrude(-(OUTER_W / 2.0 - CAV_X_MAX + 2.5))
        )
        frame = frame.cut(slot)

    return frame


def build_backplate() -> cq.Workplane:
    """Build the 2.5mm non-metal RF-transparent flush backplate (PC/Acrylic/POM)."""
    bp = (
        cq.Workplane("XY")
        .workplane(offset=Z_BACK)
        .rect(BP_W, BP_H)
        .extrude(BP_THICK)
        .edges("|Z")
        .fillet(BP_R)
    )

    # 4 M2 countersunk/counterbored screw holes (flush with Z_BACK)
    for sx in (-SCREW_X, SCREW_X):
        for sy in (-SCREW_Y, SCREW_Y):
            thru = (
                cq.Workplane("XY")
                .workplane(offset=Z_BACK - 0.5)
                .center(sx, sy)
                .circle(M2_CLEAR_D / 2.0)
                .extrude(BP_THICK + 1.0)
            )
            csink = (
                cq.Workplane("XY")
                .workplane(offset=Z_BACK - 0.1)
                .center(sx, sy)
                .circle(M2_CSINK_D / 2.0)
                .extrude(M2_CSINK_DEPTH + 0.1)
            )
            bp = bp.cut(thru).cut(csink)

    return bp


def build_button_cap(x_pos: float = 0.0) -> cq.Workplane:
    """Build one CNC aluminum button cap (positioned at x_pos, +Y wall)."""
    # Inner flange sits inside the wall counterbore: Y in [19.85, 20.95]
    # Stem extends from Y=19.85 out to Y=OUTER_H/2 + CAP_PROTRUSION (24.00)
    y_inner = CAV_Y_MAX + 0.10               # 19.85 (0.13mm clearance to switch at 19.72)
    y_outer = OUTER_H / 2.0 + CAP_PROTRUSION # 24.00
    stem_len = y_outer - y_inner             # 4.15

    # Build centered at (x_pos, BTN_Z) along +Y
    flange = (
        cq.Workplane("XZ")
        .workplane(offset=-y_inner)
        .center(x_pos, BTN_Z)
        .circle(CAP_FLANGE_D / 2.0)
        .extrude(-CAP_FLANGE_T)
    )
    stem = (
        cq.Workplane("XZ")
        .workplane(offset=-y_inner)
        .center(x_pos, BTN_Z)
        .circle(CAP_STEM_D / 2.0)
        .extrude(-stem_len)
    )
    cap = flange.union(stem)
    # Chamfer outer button press face for smooth tactile feel
    cap = cap.faces(">Y").edges().chamfer(0.35)
    return cap


def main():
    out_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
    os.makedirs(out_dir, exist_ok=True)

    print("Building aluminum frame...")
    frame = build_alu_frame()
    cq.exporters.export(frame, os.path.join(out_dir, "alu_frame.step"))
    cq.exporters.export(frame, os.path.join(out_dir, "alu_frame.stl"), tolerance=0.02)

    print("Building RF-transparent backplate...")
    bp = build_backplate()
    cq.exporters.export(bp, os.path.join(out_dir, "backplate.step"))
    cq.exporters.export(bp, os.path.join(out_dir, "backplate.stl"), tolerance=0.02)

    print("Building button cap (qty 3)...")
    cap0 = build_button_cap(0.0)
    cq.exporters.export(cap0, os.path.join(out_dir, "button_cap.step"))
    cq.exporters.export(cap0, os.path.join(out_dir, "button_cap.stl"), tolerance=0.02)

    print("Building full enclosure assembly...")
    asm = cq.Assembly(name="ESP32_S3_AMOLED_216_Alu_Enclosure")
    asm.add(frame, name="alu_frame", color=cq.Color(0.28, 0.30, 0.33, 1.0))
    asm.add(bp, name="rf_backplate", color=cq.Color(0.12, 0.12, 0.14, 0.9))
    for i, bx in enumerate(BTN_XS, 1):
        asm.add(build_button_cap(bx), name=f"button_cap_{i}", color=cq.Color(0.35, 0.37, 0.40, 1.0))
    asm.save(os.path.join(out_dir, "enclosure_assembly.step"))

    # Print mass estimates (6061-T6 aluminum = 2.70 g/cm^3, PC = 1.20 g/cm^3)
    v_frame = frame.val().Volume() / 1000.0
    v_bp = bp.val().Volume() / 1000.0
    v_cap = cap0.val().Volume() / 1000.0
    print(f"alu_frame : {v_frame:.2f} cm^3 -> ~{v_frame * 2.70:.1f} g (6061-T6)")
    print(f"backplate : {v_bp:.2f} cm^3 -> ~{v_bp * 1.20:.1f} g (PC/Acrylic)")
    print(f"button_cap: {v_cap:.2f} cm^3 -> ~{v_cap * 2.70:.2f} g each (x3 = {v_cap * 2.70 * 3:.2f} g)")
    print(f"Total enclosure weight: ~{v_frame * 2.70 + v_bp * 1.20 + v_cap * 2.70 * 3:.1f} g")
    print(f"Exported to {out_dir}")


if __name__ == "__main__":
    main()
