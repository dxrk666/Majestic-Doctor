#!/usr/bin/env python3
"""
Generate the Majestic Doctor application icon (assets/majestic_doctor.ico)
and README preview (docs/assets/icon_preview.png).

Renders at 1024x1024 floating-point RGBA using exact analytical signed distance
fields (SDF) for horizontal symmetry, matte dark-graphite 3D shield shading,
and multi-stage Gaussian bloom for the neon crimson ECG pulse waveform.
Small icon layers (16x16 and 24x24) use optically tuned pulse thickness and
contrast so the waveform stays crisp in Windows titlebars and Explorer.
"""

from __future__ import annotations

import io
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter


SIZE = 1024


def hex_rgb(value: str) -> np.ndarray:
    value = value.lstrip("#")
    return np.array(
        [int(value[0:2], 16), int(value[2:4], 16), int(value[4:6], 16)],
        dtype=np.float32,
    ) / 255.0


def clamp01(arr: np.ndarray) -> np.ndarray:
    return np.clip(arr, 0.0, 1.0)


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = clamp01((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def build_shield_half_contour() -> np.ndarray:
    """
    Construct the right half of a strictly symmetric classic geometric shield
    in normalized coordinates centered at (0, 0), height ~0.78 (y in [-0.39, +0.39]).
    Returns an (M, 2) array of (x >= 0, y) vertices from top center to bottom tip.
    """
    y_top_peak = -0.390
    y_shoulder = -0.326
    x_shoulder = 0.340
    y_bottom = 0.390

    pts: list[tuple[float, float]] = []

    # 1. Top edge: gentle peak at center (0, -0.390) curving smoothly out to shoulder
    n_top = 48
    for i in range(n_top):
        t = i / n_top
        # Slight rounded apex transition for a refined geometric point
        x = x_shoulder * t
        y = y_top_peak + (y_shoulder - y_top_peak) * (0.28 * t + 0.72 * (t ** 1.45))
        pts.append((x, y))

    # 2. Small clean corner bevel at top-right shoulder
    # Cubic Bezier from shoulder slightly down the upper side and sweeping smoothly to bottom point
    # Split into upper side curve (gentle inward taper) + lower ogive sweep to crisp bottom tip
    p0 = np.array([x_shoulder, y_shoulder], dtype=np.float64)
    p1 = np.array([0.344, -0.115], dtype=np.float64)
    p2 = np.array([0.305, 0.145], dtype=np.float64)
    p3 = np.array([0.000, y_bottom], dtype=np.float64)

    n_side = 96
    for i in range(n_side + 1):
        t = i / n_side
        mt = 1.0 - t
        p = (mt ** 3) * p0 + 3 * (mt ** 2) * t * p1 + 3 * mt * (t ** 2) * p2 + (t ** 3) * p3
        pts.append((float(p[0]), float(p[1])))

    return np.array(pts, dtype=np.float32)


def compute_shield_sdf(xx: np.ndarray, yy: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Compute exact signed distance field (in pixels at SIZE=1024, positive inside)
    and unit outward normal (nx, ny) for the symmetric shield.
    """
    ax = np.abs(xx)  # Fold horizontally for guaranteed mathematical symmetry
    contour = build_shield_half_contour()

    # Exact point-to-polyline distance against right-half segments
    min_d2 = np.full(ax.shape, np.inf, dtype=np.float32)
    best_dx = np.zeros(ax.shape, dtype=np.float32)
    best_dy = np.zeros(ax.shape, dtype=np.float32)

    for i in range(len(contour) - 1):
        x0, y0 = float(contour[i, 0]), float(contour[i, 1])
        x1, y1 = float(contour[i + 1, 0]), float(contour[i + 1, 1])
        vx = x1 - x0
        vy = y1 - y0
        len2 = vx * vx + vy * vy
        if len2 < 1e-12:
            continue
        t = clamp01(((ax - x0) * vx + (yy - y0) * vy) / len2)
        px = x0 + t * vx
        py = y0 + t * vy
        dx = ax - px
        dy = yy - py
        d2 = dx * dx + dy * dy
        closer = d2 < min_d2
        min_d2 = np.where(closer, d2, min_d2)
        best_dx = np.where(closer, dx, best_dx)
        best_dy = np.where(closer, dy, best_dy)

    # Exact inside test by ray-casting across the folded right-half contour
    # (for ax >= 0, a horizontal ray to +infinity crosses the contour once iff inside)
    inside = np.zeros(ax.shape, dtype=bool)
    for i in range(len(contour) - 1):
        x0, y0 = float(contour[i, 0]), float(contour[i, 1])
        x1, y1 = float(contour[i + 1, 0]), float(contour[i + 1, 1])
        cond_y = (y0 > yy) != (y1 > yy)
        if not np.any(cond_y):
            continue
        denom = (y1 - y0) if abs(y1 - y0) > 1e-9 else 1e-9
        x_int = x0 + (yy - y0) * (x1 - x0) / denom
        cross = cond_y & (ax < x_int)
        inside ^= cross

    dist = np.sqrt(min_d2) * SIZE
    sdf = np.where(inside, dist, -dist)

    # Approximate outward normal in original (unfolded) x coordinates
    inv_len = 1.0 / np.maximum(np.sqrt(min_d2), 1e-6)
    sign_out = np.where(inside, -1.0, 1.0).astype(np.float32)
    nx_folded = best_dx * inv_len * sign_out
    nx = np.where(xx < 0.0, -nx_folded, nx_folded)
    ny = best_dy * inv_len * sign_out
    return sdf, nx, ny


def build_ecg_polyline() -> list[tuple[float, float, float]]:
    """
    ECG waveform profile from left to right in centered coords x, y in [-0.5, 0.5]:
      flat tapered entry -> small P-wave tooth up -> Q dip down ->
      tall sharp main R peak slightly right of center -> deep sharp S trough down ->
      medium T peak up -> small bounce down -> flat tapered tail to the right.
    Third tuple element is relative width multiplier (0.0 at sharp tapered ends).
    """
    y0 = 0.015  # Visual center of the shield body
    return [
        (-0.445, y0, 0.00),       # Sharp tapered left tip (outside shield edge ~-0.33)
        (-0.345, y0, 0.78),       # Crossing left bevel
        (-0.245, y0, 1.00),       # Flat entry inside shield
        (-0.205, y0 - 0.052, 1.00),  # Small upward tooth
        (-0.165, y0, 1.00),       # Return to baseline
        (-0.125, y0, 1.00),       # Short flat before dip
        (-0.088, y0 + 0.072, 1.02),  # Dip down
        (0.024, y0 - 0.258, 1.08),   # Tall sharp main peak slightly right of center
        (0.090, y0 + 0.208, 1.05),   # Deep sharp trough down
        (0.155, y0 - 0.108, 1.02),   # Medium upward peak
        (0.198, y0 + 0.044, 0.98),   # Small bounce down
        (0.236, y0, 0.96),        # Return to baseline
        (0.345, y0, 0.78),        # Crossing right bevel
        (0.445, y0, 0.00),        # Sharp tapered right tip (outside shield edge ~+0.33)
    ]


def compute_ecg_field(
    xx: np.ndarray,
    yy: np.ndarray,
    base_half_width_px: float,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Returns:
      - signed_gap_px: distance from pixel to tapered stroke boundary (<= 0 inside stroke)
      - center_dist_px: distance to polyline centerline (in px)
      - peak_weight: [0..1] emphasis strongest near the sharp ECG peaks
    """
    pts = build_ecg_polyline()
    min_gap = np.full(xx.shape, np.inf, dtype=np.float32)
    min_center = np.full(xx.shape, np.inf, dtype=np.float32)

    for i in range(len(pts) - 1):
        x0, y0, w0 = pts[i]
        x1, y1, w1 = pts[i + 1]
        vx = x1 - x0
        vy = y1 - y0
        len2 = vx * vx + vy * vy
        if len2 < 1e-12:
            continue
        t = clamp01(((xx - x0) * vx + (yy - y0) * vy) / len2)
        px = x0 + t * vx
        py = y0 + t * vy
        dist_px = np.sqrt((xx - px) ** 2 + (yy - py) ** 2) * SIZE
        local_w = (w0 + t * (w1 - w0)) * base_half_width_px
        gap = dist_px - local_w
        min_gap = np.minimum(min_gap, gap)
        min_center = np.minimum(min_center, dist_px)

    # Peak emphasis: strongest around the main tall peak, deep trough, and medium peak
    peak_centers = [
        (0.024, 0.015 - 0.258, 0.145),
        (0.090, 0.015 + 0.208, 0.130),
        (0.155, 0.015 - 0.108, 0.105),
        (-0.088, 0.015 + 0.072, 0.085),
    ]
    peak_w = np.zeros(xx.shape, dtype=np.float32)
    for cx, cy, rad in peak_centers:
        d = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)
        peak_w = np.maximum(peak_w, clamp01(1.0 - d / rad))

    return min_gap, min_center, peak_w


def render_master(
    pulse_width_scale: float = 1.0,
    pulse_contrast_boost: float = 0.0,
    glow_scale: float = 1.0,
) -> np.ndarray:
    """
    Render 1024x1024 RGBA float32 array in [0..1] (straight alpha).
    Background outside shield & neon glow is strictly transparent.
    """
    coords = (np.arange(SIZE, dtype=np.float32) + 0.5) / SIZE - 0.5
    xx, yy = np.meshgrid(coords, coords)

    sdf, nx, ny = compute_shield_sdf(xx, yy)

    # ---- 1. Matte Dark Graphite Shield ----
    bevel_w = 34.0
    groove_w = 14.0
    inner_start = bevel_w + groove_w

    col_bevel_tl = hex_rgb("#2E3138")
    col_bevel_br = hex_rgb("#1E2026")
    col_top_rim = hex_rgb("#3E424B")
    col_groove = hex_rgb("#111317")
    col_left = hex_rgb("#24262C")
    col_right = hex_rgb("#1A1C21")

    # Outer shield anti-aliased alpha
    shield_alpha = smoothstep(-1.1, 1.1, sdf)

    # Diagonal lighting parameter along bevel (0 at top-left -> 1 at bottom-right)
    diag = clamp01((xx + yy + 0.62) / 1.24)
    bevel_rgb = col_bevel_tl * (1.0 - diag[..., None]) + col_bevel_br * diag[..., None]

    # Subtle bright specular bevel highlight along upper outer edge (#3E424B)
    # Normal points upward/top-left on the top gable and upper shoulders
    up_facing = clamp01((-ny * 0.85 - nx * 0.25 - 0.15) / 0.85)
    rim_band = (1.0 - smoothstep(1.5, 9.0, sdf)) * smoothstep(-0.8, 1.0, sdf)
    rim_mask = rim_band * up_facing * smoothstep(0.08, -0.34, yy)
    bevel_rgb = bevel_rgb * (1.0 - rim_mask[..., None]) + col_top_rim * rim_mask[..., None]

    # Subtle secondary bevel ridge right before the groove
    outer_groove_lip = smoothstep(bevel_w - 6.0, bevel_w - 1.0, sdf) * (1.0 - smoothstep(bevel_w - 0.8, bevel_w + 0.8, sdf))
    bevel_rgb = bevel_rgb * (1.0 - 0.18 * outer_groove_lip[..., None])

    # Inner shield field: exact vertical center split (left #24262C, right #1A1C21)
    # Anti-aliased 1.5px crease right along x == 0
    right_blend = smoothstep(-0.75 / SIZE, 0.75 / SIZE, xx)
    inner_rgb = col_left * (1.0 - right_blend[..., None]) + col_right * right_blend[..., None]

    # Very subtle vertical studio gradient on matte graphite faces (keeps true target colors)
    vert_shade = 1.0 + 0.045 * clamp01((-yy + 0.35) / 0.75) - 0.025
    inner_rgb = clamp01(inner_rgb * vert_shade[..., None])

    # Crisp subtle vertical center bevel highlight on left side of center seam
    center_seam_hi = (1.0 - smoothstep(0.0, 2.2 / SIZE, np.abs(xx + 1.1 / SIZE))) * smoothstep(inner_start, inner_start + 8.0, sdf)
    inner_rgb = clamp01(inner_rgb + center_seam_hi[..., None] * 0.028)

    # Subtle recessed shadow right inside groove edge on inner field
    inner_edge_ao = 1.0 - 0.20 * (1.0 - smoothstep(inner_start, inner_start + 12.0, sdf))
    inner_rgb = inner_rgb * inner_edge_ao[..., None]

    # Combine bevel -> recessed groove (#111317) -> inner field with crisp anti-aliased transitions
    in_groove = smoothstep(bevel_w - 1.0, bevel_w + 1.0, sdf)
    in_field = smoothstep(inner_start - 1.0, inner_start + 1.0, sdf)

    shield_rgb = bevel_rgb * (1.0 - in_groove[..., None]) + col_groove * in_groove[..., None]
    shield_rgb = shield_rgb * (1.0 - in_field[..., None]) + inner_rgb * in_field[..., None]

    # ---- 2. Neon Crimson ECG Pulse Line & Multi-Layer Bloom ----
    base_half_w = 11.5 * pulse_width_scale
    gap_px, center_dist_px, peak_w = compute_ecg_field(xx, yy, base_half_w)

    # Anti-aliased pulse core silhouette
    pulse_alpha = 1.0 - smoothstep(-1.1, 1.1, gap_px)

    # Horizontal color gradient: #D91656 at outer edges -> #FF1E56 / #FF3868 in center
    center_prox = clamp01(1.0 - (np.abs(xx) / 0.42) ** 1.35)
    col_edge = hex_rgb("#D91656")
    col_mid = hex_rgb("#FF1E56")
    col_bright = hex_rgb("#FF3868")
    col_core = hex_rgb("#FF85A6")

    pulse_rgb = col_edge * (1.0 - center_prox[..., None]) + col_mid * center_prox[..., None]
    # Shift toward #FF3868 on central waveform segments
    mid_boost = clamp01(center_prox * 0.65 + peak_w * 0.55)
    pulse_rgb = pulse_rgb * (1.0 - mid_boost[..., None]) + col_bright * mid_boost[..., None]

    # Thin luminous white-pink core (#FF85A6) concentrated along center ridge & peaks
    core_w = max(2.2, base_half_w * (0.34 + 0.14 * pulse_contrast_boost))
    core_mask = (1.0 - smoothstep(0.0, core_w, center_dist_px)) * pulse_alpha
    core_strength = clamp01(0.38 + 0.52 * peak_w + 0.25 * center_prox + 0.20 * pulse_contrast_boost)
    pulse_rgb = pulse_rgb * (1.0 - (core_mask * core_strength)[..., None]) + col_core * (core_mask * core_strength)[..., None]

    # Extra bright peak tips for micro-icon pop
    if pulse_contrast_boost > 0.0:
        pulse_rgb = clamp01(pulse_rgb + (core_mask * peak_w * 0.14 * pulse_contrast_boost)[..., None])

    # ---- 3. Gaussian Bloom & Matte Shield Reflection ----
    # Mask glow taper near canvas perimeter so alpha is strictly 0.0 at image borders
    edge_pad = np.maximum(np.abs(xx), np.abs(yy))
    canvas_fade = 1.0 - smoothstep(0.455, 0.495, edge_pad)

    tight_glow = gaussian_filter(pulse_alpha, sigma=10.0 * glow_scale) * canvas_fade
    mid_glow = gaussian_filter(pulse_alpha, sigma=28.0 * glow_scale) * canvas_fade
    wide_reflect = gaussian_filter(pulse_alpha, sigma=58.0 * glow_scale) * canvas_fade

    # Reflection on matte graphite shield surface (illuminates the shield subtly)
    shield_reflect_strength = clamp01(wide_reflect * 0.55 + mid_glow * 0.45) * shield_alpha
    # Slight difference between left and right halves preserves 3D depth under neon light
    reflect_tint = hex_rgb("#FF1E56")
    lit_shield_rgb = clamp01(
        shield_rgb
        + reflect_tint * (shield_reflect_strength * (0.34 + 0.06 * (1.0 - right_blend)))[..., None]
    )

    # Outer neon bloom aura (visible both on shield and gently extending around outer pulse tips)
    glow_color = hex_rgb("#FF1E56")
    bloom_intensity = clamp01(tight_glow * 0.72 + mid_glow * 0.34)
    # Keep external transparent-bg bloom clean and tightly focused around the pulse
    ext_bloom_alpha = clamp01(tight_glow * 0.52 + mid_glow * 0.20) * (1.0 - shield_alpha)

    # Composite in premultiplied RGBA space:
    # Base layer: lit matte shield
    out_a = shield_alpha
    out_rgb_pre = lit_shield_rgb * shield_alpha[..., None]

    # Add subtle external bloom outside shield
    out_rgb_pre = out_rgb_pre + glow_color * ext_bloom_alpha[..., None]
    out_a = clamp01(out_a + ext_bloom_alpha * (1.0 - out_a))

    # Add inner tight bloom on top of shield before crisp pulse stroke
    inner_bloom = bloom_intensity * shield_alpha * 0.58
    out_rgb_pre = clamp01(out_rgb_pre + glow_color * inner_bloom[..., None])

    # Composite crisp neon pulse stroke over shield + bloom (Porter-Duff SrcOver in premul)
    pulse_pre = pulse_rgb * pulse_alpha[..., None]
    out_rgb_pre = pulse_pre + out_rgb_pre * (1.0 - pulse_alpha[..., None])
    out_a = pulse_alpha + out_a * (1.0 - pulse_alpha)

    # Un-premultiply safely to straight RGBA float32
    safe_a = np.where(out_a > 1e-6, out_a, 1.0)
    out_rgb = np.where(out_a[..., None] > 1e-6, clamp01(out_rgb_pre / safe_a[..., None]), 0.0)

    rgba = np.zeros((SIZE, SIZE, 4), dtype=np.float32)
    rgba[..., :3] = out_rgb
    rgba[..., 3] = clamp01(out_a)
    return rgba


def downsample_premultiplied(rgba_f32: np.ndarray, target_size: int) -> Image.Image:
    """
    High-quality premultiplied-alpha Lanczos downsampling to prevent dark halos
    around anti-aliased transparent edges.
    """
    a = rgba_f32[..., 3:4]
    pre = np.empty_like(rgba_f32)
    pre[..., :3] = rgba_f32[..., :3] * a
    pre[..., 3:4] = a

    # Resize each channel independently as 32-bit float image via Pillow LANCZOS
    channels = []
    for c in range(4):
        ch_img = Image.fromarray(pre[..., c], mode="F")
        ch_resized = ch_img.resize((target_size, target_size), resample=Image.Resampling.LANCZOS)
        channels.append(np.asarray(ch_resized, dtype=np.float32))

    resized = np.stack(channels, axis=-1)
    ra = clamp01(resized[..., 3:4])
    safe_a = np.where(ra > 1e-5, ra, 1.0)
    rgb = np.where(ra > 1e-5, clamp01(resized[..., :3] / safe_a), 0.0)

    out_u8 = np.empty((target_size, target_size, 4), dtype=np.uint8)
    out_u8[..., :3] = np.round(rgb * 255.0).astype(np.uint8)
    out_u8[..., 3] = np.round(ra[..., 0] * 255.0).astype(np.uint8)
    return Image.fromarray(out_u8, mode="RGBA")


def encode_png_bytes(img: Image.Image) -> bytes:
    buf = io.BytesIO()
    img.save(buf, format="PNG", optimize=True)
    return buf.getvalue()


def encode_dib_rgba32(img: Image.Image) -> bytes:
    """
    Encode an RGBA Pillow image as a 32-bit BGRA Windows ICO DIB payload
    (40-byte BITMAPINFOHEADER + bottom-up BGRA XOR bitmap + 1-bit AND mask).
    """
    w, h = img.size
    arr = np.asarray(img.convert("RGBA"), dtype=np.uint8)

    # Bottom-up BGRA pixel order
    flipped = arr[::-1, :, :]
    bgra = np.empty_like(flipped)
    bgra[..., 0] = flipped[..., 2]  # B
    bgra[..., 1] = flipped[..., 1]  # G
    bgra[..., 2] = flipped[..., 0]  # R
    bgra[..., 3] = flipped[..., 3]  # A
    xor_bytes = bgra.tobytes()

    # 1-bit AND mask: 1 bit per pixel (1 = transparent where alpha == 0), padded to 4-byte rows
    row_stride = ((w + 31) // 32) * 4
    and_mask = bytearray(row_stride * h)
    alpha_flipped = flipped[..., 3]
    for y in range(h):
        row_off = y * row_stride
        for x in range(w):
            if alpha_flipped[y, x] == 0:
                and_mask[row_off + (x // 8)] |= 0x80 >> (x % 8)

    header = struct.pack(
        "<IIIHHIIIIII",
        40,                       # biSize
        w,                        # biWidth
        h * 2,                    # biHeight (XOR + AND)
        1,                        # biPlanes
        32,                       # biBitCount
        0,                        # biCompression (BI_RGB)
        len(xor_bytes) + len(and_mask),  # biSizeImage
        0,                        # biXPelsPerMeter
        0,                        # biYPelsPerMeter
        0,                        # biClrUsed
        0,                        # biClrImportant
    )
    return header + xor_bytes + bytes(and_mask)


def write_ico(path: Path, layers: list[tuple[int, Image.Image, bool]]) -> None:
    """
    Write multi-resolution Windows .ico file.
    `layers`: list of (size, RGBA Image, use_png_compression).
    """
    payloads: list[tuple[int, bytes]] = []
    for sz, img, use_png in layers:
        data = encode_png_bytes(img) if use_png else encode_dib_rgba32(img)
        payloads.append((sz, data))

    header = struct.pack("<HHH", 0, 1, len(payloads))
    offset = 6 + 16 * len(payloads)
    entries = bytearray()
    for sz, data in payloads:
        dim = 0 if sz >= 256 else sz
        entries.extend(struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset))
        offset += len(data)

    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as f:
        f.write(header)
        f.write(entries)
        for _, data in payloads:
            f.write(data)


def main() -> None:
    repo_root = Path(__file__).resolve().parent.parent
    ico_out = repo_root / "assets" / "majestic_doctor.ico"
    preview_out = repo_root / "docs" / "assets" / "icon_preview.png"

    print("Rendering 1024x1024 master icon...")
    master_std = render_master(pulse_width_scale=1.00, pulse_contrast_boost=0.05, glow_scale=1.00)
    print("Rendering optical-tuned 24px master...")
    master_24 = render_master(pulse_width_scale=1.32, pulse_contrast_boost=0.55, glow_scale=0.82)
    print("Rendering optical-tuned 16px master...")
    master_16 = render_master(pulse_width_scale=1.52, pulse_contrast_boost=0.95, glow_scale=0.65)

    # Verify strict transparency on outer border of master
    border_max_a = max(
        float(master_std[0, :, 3].max()),
        float(master_std[-1, :, 3].max()),
        float(master_std[:, 0, 3].max()),
        float(master_std[:, -1, 3].max()),
    )
    print(f"Outer border max alpha: {border_max_a:.6f}")

    # Build multi-size ICO layers (256 PNG-compressed; 128..16 32-bit RGBA DIB)
    layers: list[tuple[int, Image.Image, bool]] = [
        (256, downsample_premultiplied(master_std, 256), True),
        (128, downsample_premultiplied(master_std, 128), False),
        (64, downsample_premultiplied(master_std, 64), False),
        (48, downsample_premultiplied(master_std, 48), False),
        (32, downsample_premultiplied(master_std, 32), False),
        (24, downsample_premultiplied(master_24, 24), False),
        (16, downsample_premultiplied(master_16, 16), False),
    ]

    write_ico(ico_out, layers)
    print(f"Wrote {ico_out} ({ico_out.stat().st_size:,} bytes, {len(layers)} layers)")

    # Save 512x512 preview composited cleanly over #141518
    icon_512 = downsample_premultiplied(master_std, 512)
    bg = Image.new("RGBA", (512, 512), (0x14, 0x15, 0x18, 255))
    preview = Image.alpha_composite(bg, icon_512).convert("RGB")
    preview_out.parent.mkdir(parents=True, exist_ok=True)
    preview.save(preview_out, format="PNG", optimize=True)
    print(f"Wrote {preview_out} ({preview_out.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
