// Holdover — the in-plugin legend (opened with the "?" button).
#pragma once

namespace hv::manual
{
struct Entry { const char* name; const char* text; };
struct Group { const char* title; const char* jp; const Entry* entries; int count; };

static const Entry delayEntries[] {
    { "TIME", u8"Repeat time as a note value synced to Ableton's tempo, from 1/64 to 2 bars. T = triplet, D = dotted." },
    { "GLIDE", u8"How fast the delay reaches a new TIME. Short = almost instant; long = the tape head drifts slowly and the repeats bend up or down in pitch, like a tape delay." },
    { "FEEDBACK", u8"How much signal goes back into the delay: how many repeats and how long they live." },
    { "HOLD", u8"Freezes what is in the delay right now: the repeats loop forever and no new sound is recorded." },
};
static const Entry resEntries[] {
    { "BANDS", u8"How many resonant bands the signal is split into (3-128). Every band has its own gate and its own rhythm." },
    { "LOW FREQ / HIGH FREQ", u8"Lowest and highest band frequencies; the bands are spread evenly in octaves between them." },
    { "RESONANCE", u8"How sharp the bands are. Low = gentle filters; high = the bands ring and sing notes like a resonator or a synth." },
    { "STEREO", u8"Spreads the bands across the stereo field." },
};
static const Entry colourEntries[] {
    { "TUBE · DRIVE", u8"Tube saturation. DRIVE sets how much. It sits inside the feedback loop, so every repeat gets a little thicker." },
    { "WOBBLE · WOW", u8"Tape pitch drift. WOW sets the depth of the slow drift (plus a fast flutter)." },
    { "COMP · THRESHOLD", u8"Compressor on the wet signal. The lower the threshold, the harder it squeezes and the denser the tails." },
    { "REVERB · AMOUNT", u8"Reverb after the gates; AMOUNT sets how much is mixed in." },
    { "PLATE / SPRING / SPACE", u8"Reverb type: a studio plate, a guitar-amp spring with its boing, or a long drifting cosmic space." },
};
static const Entry tapeEntries[] {
    { "TAPE", u8"Six tape machines; each one remembers the movement of one knob for up to 10 seconds. Click an empty reel to arm it (it blinks red). Grab any slider and recording starts; the orange arc shows the memory left. Let go and the movement loops at once (green reel, a marker on the slider). Grab that knob yourself and the loop steps aside while you hold it. Click a green reel to erase its loop." },
};
static const Entry rhythmEntries[] {
    { "STEP", u8"Length of one gate step, from 1/4 to 1/32 (T = triplet)." },
    { "BARS MIN / MAX", u8"Rhythm cycle length for the bands, 2 to 8 bars. Each band picks its own length from this range, so the bands drift apart like polyrhythms." },
    { "DENSITY", u8"How many steps are open, from silence to a constant sound." },
    { "VARIATION", u8"How different the bands are: 0 = all play the same rhythm, 100% = each has its own." },
    { "GATE", u8"How long an open step lasts, from a short click to the full step." },
    { "SWING", u8"Delays every second step for groove." },
    { "GROOVE SPREAD", u8"Gives every band its own swing so they breathe differently." },
    { "SEED", u8"Picks one variant of the random rhythm. The same number always gives the same pattern; a different number is a new roll of the dice with the same settings." },
};
static const Entry envEntries[] {
    { "ATTACK", u8"How fast a gate opens: a click or a slow swell." },
    { "ATTACK RANDOM", u8"Spreads attack times across the bands: some click, some swell." },
    { "FADE OUT", u8"How long a band takes to fade after its gate closes." },
    { "FADE RANDOM", u8"Spreads fade times across the bands." },
};
static const Entry outEntries[] {
    { "DRY / WET", u8"Balance between the original and the processed sound." },
    { "OUTPUT", u8"Overall output level. A soft limiter keeps the output from jumping above about +6 dB." },
};
static const Entry screenEntries[] {
    { "SIGIL", u8"A sign drawn from all the settings: petals = BANDS, echo rings = FEEDBACK and TIME, sharpness = RESONANCE, distortion = VARIATION and SEED. It pulses with the gates. The code in the corner is the name of the current sound." },
    { "GATE MATRIX", u8"The bands' rhythm over the current 16 steps: orange = open, the bright column = the playhead. Click a row to pick that band for fine editing (the Band ... parameters in Ableton's list)." },
    { "SYNC · STEP · GATE", u8"Tempo and time signature from Ableton, the current step, and the main gate light." },
};
static const Entry hiddenEntries[] {
    { "IN ABLETON'S LIST", u8"Feedback Path, Flutter, Wow Rate, Wobble Target, Tube Warmth, Comp Ratio / Attack / Release / Makeup / Position, Reverb Size / Decay / Damping / Pre-delay, Low / Mid / High groups, Band ... (single-band settings), Envelope Seed." },
};

static const Group groups[] {
    { "DELAY", u8"遅延", delayEntries, 4 },
    { "RESONATOR", u8"共鳴", resEntries, 4 },
    { "COLOUR", u8"色彩", colourEntries, 5 },
    { "TAPE", u8"録音", tapeEntries, 1 },
    { "RHYTHM", u8"律動", rhythmEntries, 8 },
    { "ENVELOPE", u8"包絡", envEntries, 4 },
    { "OUTPUT", u8"出力", outEntries, 2 },
    { "SCREEN", u8"画面", screenEntries, 3 },
    { "MORE", u8"他", hiddenEntries, 1 },
};
} // namespace hv::manual
