"""Shared physical data and helpers for the Phase-1 string-core prototypes.

Every value here is taken from docs/RESEARCH.md; [est] values are marked.
Units are SI throughout (m, s, N, kg).

Coordinates: x is measured from the BRIDGE (x = 0) towards the nut / stopping
finger (x = Ls). The vertical polarisation v is perpendicular to the fingerboard
(positive = away from the board); the horizontal polarisation w is parallel to
the top. The fingerboard is a barrier at v = -gap(x).
"""
from __future__ import annotations

import dataclasses
import math
from pathlib import Path

import numpy as np
import soundfile as sf
from scipy import signal

SCALE_LENGTH = 1.05          # m, 3/4 bass [cited]
FINGERBOARD_END = 0.17       # m from bridge where the board ends [est: ~88 cm board]
NUT_GAP = 0.0008             # m, string height over the board at the nut [est]
OPEN_MIDI = {"E": 28, "A": 33, "D": 38, "G": 43}
STRING_ORDER = ["E", "A", "D", "G"]


def midi_to_hz(m: float, a4: float = 440.0) -> float:
    return a4 * 2.0 ** ((m - 69.0) / 12.0)


@dataclasses.dataclass
class Material:
    name: str
    tension: dict           # N per string
    inharmonicity: dict     # B for the OPEN string length
    axial_stiffness: dict   # EA (N) for tension modulation
    t60_dc: float           # s, T60 at the fundamental region
    t60_fc: float           # Hz, corner of T60(f) = T0 / (1 + (f/fc)^p)
    t60_p: float
    vertical_t60_scale: float  # vertical polarisation decays faster [cited mechanism]
    pol_detune_cents: float
    collision_stiffness: float  # K (N/m^(alpha+1) per metre of board) [est]
    collision_alpha: float


# Tensions [cited]: Spirocore medium ≈ 72.8/70.5/68.3/67.2 lb; gut (Gamut) ≈ 161/158/155/145 N.
STEEL = Material(
    name="steel",
    tension={"E": 324.0, "A": 314.0, "D": 304.0, "G": 299.0},
    inharmonicity={"E": 1.0e-4, "A": 1.2e-4, "D": 1.5e-4, "G": 1.8e-4},  # [est]
    axial_stiffness={"E": 1.6e5, "A": 1.4e5, "D": 1.2e5, "G": 1.0e5},   # [est] steel core
    t60_dc=6.0, t60_fc=450.0, t60_p=1.15,  # corpus HF decay (Phase 4; was 300 Hz, 1.3 [est])
    vertical_t60_scale=0.3, pol_detune_cents=0.4,
    collision_stiffness=5.0e11, collision_alpha=1.5,
)
GUT = Material(
    name="gut",
    tension={"E": 161.0, "A": 158.0, "D": 155.0, "G": 145.0},
    inharmonicity={"E": 5.0e-5, "A": 8.0e-5, "D": 2.0e-4, "G": 3.0e-4},  # [est]
    axial_stiffness={"E": 6.0e4, "A": 5.0e4, "D": 3.5e4, "G": 2.0e4},   # [est]
    t60_dc=2.5, t60_fc=120.0, t60_p=1.5,                                 # [est]
    vertical_t60_scale=0.35, pol_detune_cents=0.8,
    collision_stiffness=1.0e11, collision_alpha=1.5,
)
MATERIALS = {"steel": STEEL, "gut": GUT}

# Action (gap at the end of the fingerboard), medium setup [cited]: G 6–7 mm … E 9–10 mm.
ACTION_MEDIUM = {"E": 0.0095, "A": 0.0085, "D": 0.0075, "G": 0.0065}
ACTION_SLAP_LOW = {k: v * 0.65 for k, v in ACTION_MEDIUM.items()}  # slap players set it low [est]


@dataclasses.dataclass
class StringSetup:
    """One string, stopped at `semitones` above open."""
    string: str = "A"
    semitones: int = 0
    material: Material = dataclasses.field(default_factory=lambda: STEEL)
    action: dict = dataclasses.field(default_factory=lambda: dict(ACTION_MEDIUM))

    @property
    def open_f0(self) -> float:
        return midi_to_hz(OPEN_MIDI[self.string])

    @property
    def f0(self) -> float:
        return midi_to_hz(OPEN_MIDI[self.string] + self.semitones)

    @property
    def length(self) -> float:
        """Vibrating length from bridge to stopping finger / nut."""
        return SCALE_LENGTH * 2.0 ** (-self.semitones / 12.0)

    @property
    def tension(self) -> float:
        return self.material.tension[self.string]

    @property
    def wave_speed(self) -> float:
        return 2.0 * SCALE_LENGTH * self.open_f0

    @property
    def linear_density(self) -> float:
        return self.tension / self.wave_speed ** 2

    @property
    def inharmonicity(self) -> float:
        # B ∝ 1/L²: shorter stopped strings are relatively stiffer.
        return self.material.inharmonicity[self.string] * (SCALE_LENGTH / self.length) ** 2

    @property
    def axial_stiffness(self) -> float:
        return self.material.axial_stiffness[self.string]

    def t60(self, f: np.ndarray | float, vertical: bool = False) -> np.ndarray | float:
        m = self.material
        t = m.t60_dc / (1.0 + (np.asarray(f) / m.t60_fc) ** m.t60_p)
        return t * (m.vertical_t60_scale if vertical else 1.0)

    def gap(self, x: np.ndarray) -> np.ndarray:
        """String-to-board distance at x (m). Zero where there is no board (x < FINGERBOARD_END
        returns +inf). Linear from the action at the end of the board to the nut gap (open
        string) or to zero at the stopping finger (stopped string)."""
        x = np.asarray(x, dtype=float)
        g_end = self.action[self.string]
        g_far = NUT_GAP if self.semitones == 0 else 0.0
        # Height above the board falls linearly between the end of the board and the nut;
        # for a stopped string the far end is the finger at x = Ls where the gap is 0.
        frac = np.clip((x - FINGERBOARD_END) / max(self.length - FINGERBOARD_END, 1e-6), 0.0, 1.0)
        g = g_end + (g_far - g_end) * frac
        return np.where(x < FINGERBOARD_END, np.inf, g)


# --------------------------------------------------------------------------- excitations

@dataclasses.dataclass
class Excitation:
    """Initial conditions for one string, in physical units.

    kind: 'pizz' | 'slap' | 'snap' | 'handslap' | 'ghost'
    position: pluck / strike centre, metres from the bridge (absolute, so the
              right hand stays at the end of the board whatever note is stopped).
    width: finger / palm contact width (m).
    amplitude_h, amplitude_v: initial displacement (m) per polarisation.
    velocity_v: initial transverse velocity of the struck region (m/s, negative = into board).
    release_time: finger release duration (s) -> low-pass on the excitation.
    mute_after: if set, left-hand / palm mute engages after this many seconds.
    """
    kind: str = "pizz"
    position: float = 0.24
    width: float = 0.03
    amplitude_h: float = 0.005
    amplitude_v: float = 0.0008
    velocity_v: float = 0.0
    release_time: float = 0.003
    force_peak: float = 0.0          # N, external push (palm) towards the board
    force_duration: float = 0.0      # s, half-sine force pulse length
    mute_after: float | None = None
    mute_t60: float = 0.05


def pizz(velocity: float = 0.7) -> Excitation:
    """Jazz pizzicato: side of the finger, pulled roughly parallel to the top."""
    return Excitation(kind="pizz", position=0.24, width=0.04,
                      amplitude_h=0.002 + 0.006 * velocity, amplitude_v=0.0005 + 0.001 * velocity,
                      release_time=0.006 - 0.003 * velocity)


def slap_pull(velocity: float = 0.8) -> Excitation:
    """Slap 'pull': string pulled away from the board and released; it snaps back and
    hits the fingerboard [RESEARCH §2.2 A]."""
    return Excitation(kind="slap", position=0.26, width=0.025,
                      amplitude_h=0.002, amplitude_v=0.008 + 0.017 * velocity,
                      release_time=0.0008)


def snap(velocity: float = 1.0) -> Excitation:
    """Bartók pizz: bigger pull, sharper release."""
    return Excitation(kind="snap", position=0.30, width=0.02,
                      amplitude_h=0.001, amplitude_v=0.015 + 0.02 * velocity, release_time=0.0005)


def hand_slap(velocity: float = 0.8) -> Excitation:
    """Open hand drives the strings into the board, then stays / left hand mutes
    [RESEARCH §2.2 B]."""
    # A static ~4 N at this point bends the A string ~6 mm (δ = P x (L−x) / (T L)), so a
    # 10–40 N, ~7 ms palm push reliably drives the strings into the board.
    return Excitation(kind="handslap", position=0.33, width=0.09,
                      amplitude_h=0.0, amplitude_v=0.0, velocity_v=-0.5,
                      force_peak=10.0 + 30.0 * velocity, force_duration=0.007,
                      release_time=0.001, mute_after=0.010, mute_t60=0.04)


def ghost(velocity: float = 0.5) -> Excitation:
    """Dead note: plucked while the left hand rests on the string."""
    e = pizz(velocity)
    e.kind = "ghost"
    e.mute_after = 0.0
    e.mute_t60 = 0.06
    return e


def pluck_shape(x: np.ndarray, length: float, centre: float, width: float) -> np.ndarray:
    """Triangle displacement peaking at `centre` (fixed at 0 and `length`), smoothed by a
    raised-cosine finger of `width`. Peak normalised to 1."""
    centre = float(np.clip(centre, 0.02 * length, 0.98 * length))
    tri = np.where(x < centre, x / centre, (length - x) / (length - centre))
    if width > 0:
        dx = x[1] - x[0]
        n = max(1, int(round(width / dx)))
        kern = np.hanning(n + 2)[1:-1]
        kern /= kern.sum()
        tri = np.convolve(tri, kern, mode="same")
        tri[0] = tri[-1] = 0.0
    return tri / max(np.max(np.abs(tri)), 1e-12)


def force_pulse(n: int, fs: float, peak: float, duration: float) -> np.ndarray:
    """Half-sine force pulse (N) of the given duration, sampled at fs, length n."""
    f = np.zeros(n)
    m = min(n, max(1, int(duration * fs)))
    f[:m] = peak * np.sin(np.pi * np.arange(m) / m)
    return f


def strike_profile(x: np.ndarray, centre: float, width: float) -> np.ndarray:
    """Raised-cosine spatial window (peak 1) for a palm strike."""
    p = np.zeros_like(x)
    inside = np.abs(x - centre) < width / 2
    p[inside] = 0.5 * (1 + np.cos(2 * np.pi * (x[inside] - centre) / width))
    return p


def release_lowpass(f: np.ndarray, release_time: float) -> np.ndarray:
    """Spectral weighting from a finite finger release time [est]."""
    fr = 1.0 / (np.pi * max(release_time, 1e-5))
    return 1.0 / np.sqrt(1.0 + (np.asarray(f) / fr) ** 2)


# --------------------------------------------------------------------------- outputs

@dataclasses.dataclass
class CoreOutput:
    """Per-string simulation result at the simulation rate fs."""
    fs: float
    bridge_v: np.ndarray       # bridge force, vertical polarisation (N)
    bridge_h: np.ndarray       # bridge force, horizontal polarisation (N)
    collision: np.ndarray      # total fingerboard contact force (N)
    pickup_vel: np.ndarray     # string velocity at the magnetic pickup position (m/s)
    seconds_cpu: float = 0.0   # wall time of the inner loop (for CPU estimates)


def resonator_bank(x: np.ndarray, fs: float, modes: list[tuple[float, float, float]]) -> np.ndarray:
    """Parallel 2-pole resonators (freq Hz, Q, gain)."""
    y = np.zeros_like(x)
    for f, q, g in modes:
        b, a = signal.iirpeak(f, q, fs=fs)
        y += g * signal.lfilter(b, a, x)
    return y


# Body modes [cited: A0 ≈ 64 Hz, B1 ≈ 100, T1 ≈ 112–115, C3 ≈ 155 Hz; others est].
BODY_MODES = [
    (64.0, 14.0, 1.0),
    (101.0, 20.0, 0.8),
    (114.0, 24.0, 0.9),
    (155.0, 24.0, 0.6),
    (208.0, 18.0, 0.45),
    (265.0, 16.0, 0.35),
    (340.0, 14.0, 0.3),
    (430.0, 12.0, 0.25),
]


def with_preroll(x: np.ndarray, fs: float, seconds: float = 0.1) -> tuple[np.ndarray, int]:
    """Prepend a raised-cosine ramp from 0 to x[0]. A plucked/pulled string starts from a
    displaced state, so its bridge force at t=0 is a static, non-zero value that was built
    up slowly by the player. Without this, filters see a 0→F0 step = spurious click.
    (Real-time equivalent: initialise filter states to their steady state for input F0.)"""
    n = int(seconds * fs)
    ramp = x[0] * 0.5 * (1 - np.cos(np.pi * np.arange(n) / n))
    return np.concatenate([ramp, x]), n


def mic_model(out: CoreOutput, horizontal_coupling: float = 0.6) -> np.ndarray:
    """Crude 'mic in front of the bridge' model [RESEARCH §1.3, §3]:
    bridge force -> body modes + bridge hump + direct radiation, with the steep
    radiation loss below A0 that produces the 'missing fundamental'."""
    fs = out.fs
    drive, pre = with_preroll(out.bridge_v + horizontal_coupling * out.bridge_h, fs)
    body = resonator_bank(drive, fs, BODY_MODES)
    sos_hump = signal.butter(2, [300.0, 900.0], btype="bandpass", fs=fs, output="sos")
    hump = signal.sosfilt(sos_hump, drive)
    sos_direct = signal.butter(2, 2500.0, btype="lowpass", fs=fs, output="sos")
    direct = signal.sosfilt(sos_direct, drive)
    y = 1.0 * body + 0.5 * hump + 0.25 * direct
    sos_rad = signal.butter(4, 58.0, btype="highpass", fs=fs, output="sos")  # ~ -24 dB/oct below A0
    return signal.sosfilt(sos_rad, y)[pre:]


def fingerboard_pickup(out: CoreOutput, voicing_hz: float = 4000.0) -> np.ndarray:
    """K&K / Shadow-style slap pickup: contact force, high-passed, voiced at 4 or 8 kHz."""
    sos = signal.butter(2, 2000.0, btype="highpass", fs=out.fs, output="sos")
    y = signal.sosfilt(sos, out.collision)
    b, a = signal.iirpeak(voicing_hz, 1.5, fs=out.fs)
    return y + 0.7 * signal.lfilter(b, a, y)


def hand_slap_residual(fs: float, n: int, start: float, level: float, seed: int = 0) -> np.ndarray:
    """Procedural skin-on-wood 'clack' that the string model cannot produce (hand hitting
    the fingerboard itself): ~8 ms noise burst, 1–5 kHz emphasis [RESEARCH §2.2 B, est]."""
    rng = np.random.default_rng(seed)
    y = np.zeros(n)
    i0 = int(start * fs)
    m = int(0.025 * fs)
    t = np.arange(m) / fs
    burst = rng.standard_normal(m) * np.exp(-t / 0.004) * (1 - np.exp(-t / 0.0003))
    sos = signal.butter(2, [900.0, 5000.0], btype="bandpass", fs=fs, output="sos")
    burst = signal.sosfilt(sos, burst)
    thump = np.sin(2 * np.pi * 95 * t) * np.exp(-t / 0.012)
    seg = level * (burst / (np.max(np.abs(burst)) + 1e-12) + 0.5 * thump)
    end = min(n, i0 + m)
    y[i0:end] += seg[: end - i0]
    return y


def to_output_rate(x: np.ndarray, fs_sim: float, fs_out: int = 48000) -> np.ndarray:
    if int(round(fs_sim)) == fs_out:
        return x
    g = math.gcd(int(round(fs_sim)), fs_out)
    return signal.resample_poly(x, fs_out // g, int(round(fs_sim)) // g)


def write_wav(path: Path, x: np.ndarray, fs: int = 48000, peak_db: float = -3.0) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    peak = np.max(np.abs(x)) + 1e-12
    sf.write(str(path), (x / peak * 10 ** (peak_db / 20)).astype(np.float32), fs, subtype="PCM_24")


def ieq_potential_terms(eta: np.ndarray, K: float, alpha: float) -> tuple[np.ndarray, np.ndarray]:
    """IEQ quadratisation of Φ(η) = K/(α+1) [η]_+^(α+1).
    Returns (ψ = sqrt(2Φ), g = Φ'/ψ) with g = 0 where η <= 0."""
    pos = np.maximum(eta, 0.0)
    phi = K / (alpha + 1.0) * pos ** (alpha + 1.0)
    psi = np.sqrt(2.0 * phi)
    with np.errstate(divide="ignore", invalid="ignore"):
        g = np.where(pos > 0, K * pos ** alpha / np.maximum(psi, 1e-300), 0.0)
    return psi, g
