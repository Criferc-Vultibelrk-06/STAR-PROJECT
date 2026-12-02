"""Render a Meridian optical reference. Requires NumPy and FFmpeg with drawtext.

Usage: python Tools/RenderAtmosphereReference.py Docs/Images/MeridianAtmosphere.jpg
This stand-alone check uses the physical gas inventory, a spherical surface and
single scattering. The Unreal renderer adds multiple scattering and terrain.
"""
import subprocess
import sys
from pathlib import Path
import numpy as np


RADIUS = 1500.0  # All ray-tracing distances are kilometres.
GAS = np.array([.25, 0., .74, .01])  # N2, O2, CO2, Ar, mole fractions
GRAVITY = 4 * np.pi * 6.67430e-11 * 5050. * (1000. * RADIUS) / 3
PRESSURE = 4.01e17 * GRAVITY / (4 * np.pi * (1000 * RADIUS)**2)
TEMPERATURE = 252. - 28. / 3
MOLAR_MASS = GAS @ [.0280134, .0319988, .0440095, .039948]
H = 8.314462618 * TEMPERATURE / (MOLAR_MASS * GRAVITY) / 1000
HD = .12 * H
BETA_R = (PRESSURE / (1.380649e-23 * TEMPERATURE)
          * (GAS @ [5.60, 4.93, 14.1, 4.82]) * 1.e-28
          * (525.07 / np.array([680., 550., 440.]))**4)
BETA_MS = .075 / HD * .93 * np.array([.98, .95, .87])
BETA_ME = BETA_MS + .075 / HD * .07 * np.array([.65, 1., 1.7])
SOLAR = np.array([1., .90, .78])
TOP = RADIUS + 8 * H
SUN_RADIUS = np.arcsin(1260. / 24000.)


def normalized(vector):
    return vector / np.linalg.norm(vector, axis=-1, keepdims=True)


def hits(position, direction, radius):
    projection = np.sum(position * direction, axis=-1)
    disc = projection**2 - (np.sum(position * position, axis=-1) - radius**2)
    root = np.sqrt(np.maximum(disc, 0))
    return np.where(disc >= 0, -projection-root, -1), np.where(disc >= 0, -projection+root, -1)


def sunlight(position, sun):
    """Midpoint quadrature along the sun ray including planetary occultation."""
    ground, _ = hits(position, sun, RADIUS)
    _, distance = hits(position, sun, TOP)
    optical = np.zeros_like(position)
    step = distance / 16
    for i in range(16):
        altitude = np.maximum(0., np.linalg.norm(position + sun * ((i+.5)*step)[..., None], axis=-1) - RADIUS)
        optical += (np.exp(-altitude / H)[..., None] * BETA_R +
                    np.exp(-altitude / HD)[..., None] * BETA_ME) * step[..., None]
    return np.where((ground > 1.e-6)[..., None], 0., np.exp(-optical))


def render(width, height, orbit):
    eye = np.array([0., 0., RADIUS + (350. if orbit else .005)])
    pitch, fov, roll = np.radians((-37., 58., 11.) if orbit else (9., 62., 0.))
    forward = np.array([np.cos(pitch), 0., np.sin(pitch)])
    right = np.array([0., 1., 0.])
    up = np.cross(forward, right)
    right, up = np.cos(roll)*right + np.sin(roll)*up, np.cos(roll)*up - np.sin(roll)*right
    sun = normalized(np.array([.08, -.95, .29]) if orbit else np.array([.966, .259, np.tan(np.radians(7.))]))
    rows = []
    for row in range(0, height, 20):
        x, y = np.meshgrid((np.arange(width)+.5 - width/2) * 2 / width,
                           (height/2 - np.arange(row, min(row+20,height))-.5) * 2 / width)
        ray = normalized(forward + np.tan(fov/2)*(right*x[..., None] + up*y[..., None]))
        near, far = hits(eye, ray, TOP)
        near = np.maximum(0., near)
        ground, _ = hits(eye, ray, RADIUS)
        on_ground = ground > 0
        step = np.maximum(0., np.where(on_ground, ground, far)-near)/40
        cosine = np.sum(ray*sun,axis=-1)
        pr = (3 / (16*np.pi)) * (1+cosine**2)
        g = .76
        pm = (1-g*g) / (4*np.pi*(1+g*g-2*g*cosine)**1.5)
        light = np.zeros_like(ray)
        trans = np.ones_like(ray)
        for i in range(40):
            pos = eye + ray*(near+(i+.5)*step)[...,None]
            alt = np.maximum(0.,np.linalg.norm(pos,axis=-1)-RADIUS)
            gas, dust = np.exp(-alt/H)[...,None], np.exp(-alt/HD)[...,None]
            extinction = BETA_R*gas + BETA_ME*dust
            step_trans = np.exp(-extinction*step[...,None])
            source = BETA_R*gas*pr[...,None] + BETA_MS*dust*pm[...,None]
            light += trans*(1-step_trans)*source/np.maximum(1.e-25,extinction)*sunlight(pos,sun)*SOLAR
            trans *= step_trans
        ground_pos = eye + ray*np.maximum(ground,0.)[...,None]
        normal = normalized(ground_pos)
        albedo = np.array([.17,.113,.072])
        diffuse = (albedo * SOLAR * sunlight(ground_pos + normal*.00001,sun) *
                   np.maximum(0.,np.sum(normal*sun,axis=-1))[...,None] / np.pi)
        # Finite stellar disk, with radiance normalized to the same incident flux as scattering.
        sun_disk = (cosine > np.cos(SUN_RADIUS))[...,None]*SOLAR/(np.pi*np.sin(SUN_RADIUS)**2)
        light += trans*np.where(on_ground[...,None],diffuse,sun_disk)
        # Fixed exposure in both frames; use one soft shoulder and an sRGB transfer.
        exposed = light*9.
        display = exposed/(1.+exposed)
        srgb = np.where(display < .0031308, 12.92*display, 1.055*display**(1/2.4)-.055)
        rows.append(np.uint8(np.clip(255*srgb+.5,0,255)))
    return np.concatenate(rows)


def main():
    output = Path(sys.argv[1])
    output.parent.mkdir(parents=True, exist_ok=True)
    w,h=566,325
    image=np.full((453,1176,3),[15,21,29],dtype=np.uint8)
    image[68:68+h,16:16+w]=render(w,h,False)
    image[68:68+h,594:594+w]=render(w,h,True)
    windows_font=Path("C:/Windows/Fonts/segoeui.ttf")
    font="fontfile='C\\:/Windows/Fonts/segoeui.ttf'" if windows_font.exists() else "font='sans'"
    labels=[(16,12,23,"MERIDIAN   /   ATMOSPHERIC OPTICS","edf2f3"),
            (17,42,14,"Offline single-scattering reference   |   spherical ground   |   fixed exposure","abbdc6"),
            (16,400,18,"Surface horizon","edf2f3"),(594,400,18,"Orbital limb","edf2f3"),
            (16,425,13,"Eye height 5 m   /   star elevation 7 degrees","abbdc6"),
            (594,425,13,"Eye height 350 km   /   grazing daylight","abbdc6")]
    filters=",".join(f"drawtext={font}:text='{title}':fontsize={size}:fontcolor=0x{color}:x={x}:y={y}"
                     for x,y,size,title,color in labels)
    subprocess.run(["ffmpeg","-hide_banner","-loglevel","error","-y","-f","rawvideo","-pix_fmt","rgb24",
                    "-s","1176x453","-i","pipe:0","-frames:v","1","-vf",filters,"-q:v","2",str(output)],
                   input=image.tobytes(),check=True)


if __name__ == "__main__":
    main()
